//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/SegmentedControl/SegmentedControl.h"
#include "Source/Colors/Internal/ControlColors.h"
#include "Source/Views/SegmentedControl/Internal/ContentView.h"
#include "Source/Views/SegmentedControl/Internal/SegmentView.h"
#include "Source/Views/SegmentedControl/Internal/SegmentedControlPointerEffects.h"
#include "Source/Interactions/PointerInteraction/Internal/PointerArbiter/PointerArbiter.h"
#include "Source/Interactions/PointerInteraction/Internal/PointerContentEffect/PointerContentEffect.h"
#include "Source/Interactions/PointerInteraction/Internal/PointerEffectPlatterView/PointerEffectPlatterView.h"
#include "Source/Interactions/PointerInteraction/Internal/PointerGeometry.h"
#include "UiUi/Interactions/PointerInteraction/PointerInteraction.h"
#include "UiUi/Views/LiquidLens/LiquidLensView.h"
#include "UiUi/Animation/Spring.h"
#include "Source/Animation/ViewAnimation/Internal/ViewAnimationState.h"
#include "UiUi/Events/Event.h"
#include "UiUi/Gestures/PanGestureRecognizer/PanGestureRecognizer.h"
#include "UiUi/Gestures/TapGestureRecognizer/TapGestureRecognizer.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace uiui {
namespace {
void validateSegment(const Segment &segment) {
    if (!std::isfinite(segment.width) || segment.width < 0) {
        throw std::invalid_argument("Segment width must be finite and nonnegative");
    }
}

double naturalWidth(const Segment &segment) {
    // The content and the style's 9-point padding on each side (_paddingInsets), and at least twice the
    // corner radius.
    const double content = segment.image ? segment.image->size().width
                           : segment.title.empty()
                               ? 0
                               : std::ceil(detail::segmentedControl::titleSize(segment.title).width);
    return std::max(32.0, content + 18);
}

constexpr double centerDampingRatio = 0.85;
constexpr double draggedCenterResponse = 0.2;
constexpr double centerResponse = 0.4;

// +animateWithDuration:.2 delay:0 options:327685.
constexpr double selectionAnimationDuration = 0.2;

// The momentary clear: -performSelector:withObject:afterDelay: with .2 in _tapSegmentAtPoint:touchDown:.
constexpr double momentaryClearDelay = 0.2;

constexpr double mostlyInsideMargin = 70;

bool nearlyEqual(double a, double b) {
    return std::abs(a - b) < 0.001;
}

// One spring-animated scalar, retargeted as UIKit's additive view animations superpose: a new target
// keeps the current value and velocity.
struct IndicatorChannel {
    double value = 0;
    double velocity = 0;
    double target = 0;
    double response = centerResponse;
    double dampingRatio = centerDampingRatio;

    bool isSettled() const {
        return nearlyEqual(value, target) && std::abs(velocity) < 0.001;
    }

    void animate(double next, double springResponse, double springDampingRatio, double impulse) {
        const double frequency = 2 * std::numbers::pi / springResponse;
        velocity += (next - target) * frequency * frequency * impulse;
        target = next;
        response = springResponse;
        dampingRatio = springDampingRatio;
    }

    // A model change outside an animation: the presentation moves with the model and any running
    // additive animation continues around it.
    void assign(double next) {
        value += next - target;
        target = next;
    }

    void snap(double next) {
        value = target = next;
        velocity = 0;
    }

    bool advance(double dt) {
        if (isSettled()) {
            value = target;
            velocity = 0;
            return false;
        }
        Spring::fromResponse(response, dampingRatio).update(value, velocity, target, dt);
        if (isSettled()) {
            value = target;
            velocity = 0;
            return false;
        }
        return true;
    }
};
} // namespace

struct SegmentedControl::Storage {
    std::vector<Segment> segments_;
    // Physical frames in control-local coordinates, indexed by logical segment.
    std::vector<ipr::Rect> frames_;
    std::shared_ptr<View> background_;
    std::shared_ptr<View> wrapper_;
    std::shared_ptr<detail::segmentedControl::ContentView> content_;
    std::shared_ptr<LiquidLensView> lens_;
    std::optional<size_t> selectedSegment_;
    std::optional<size_t> highlightedSegment_;
    std::optional<size_t> selectionIndicatorSegment_;
    std::optional<size_t> initiallyDraggedSegment_;
    double draggedSegmentOffset_ = 0;
    std::optional<double> timestamp_;
    std::vector<double> momentaryDeadlines_;
    bool momentary_ = false;
    bool byContent_ = false;
    // touches are tracked.
    bool tracking_ = false;
    // the touch began on the selected segment and drags the indicator.
    bool selectionIndicatorDragged_ = false;
    // set by touchesEnded around its _highlightSegment:-1.
    bool endingTouch_ = false;
    // _hoveredSegment: the segment whose pointer region the pointer is in, set by
    // -pointerInteraction:willEnterRegion:animator: and cleared by -willExitRegion:.
    std::optional<size_t> hoveredSegment_;
    // the selected segment's pointer region is animating its exit.
    bool animatingHoverOut_ = false;
    // Whether the control's selection indicator lens or springs are in motion, awaiting
    // -animationDidStop:finished:.
    bool lensAnimating_ = false;
    // Whether the selection indicator exists (UIKit's _selectionIndicatorView).
    bool indicatorVisible_ = false;
    bool animationsDisabled_ = false;
    IndicatorChannel centerX_;
    IndicatorChannel width_;
    IndicatorChannel height_;
    int valueChangedDeferral_ = 0;
    int pendingValueChanges_ = 0;
    const Event *deferredEvent_ = nullptr;
};

// UIKit sends value changes after the Core Animation transaction commits, after the touch handler that
// changed the selection has finished. UiUi has no transaction; value changes emitted during touch handling
// are sent when the handler returns.
class SegmentedControl::ValueChangedDeferral {
    public:
    ValueChangedDeferral(SegmentedControl &control, const Event *event)
        : control_(std::static_pointer_cast<SegmentedControl>(control.shared_from_this())) {
        auto &s = *control_->storage_;
        if (s.valueChangedDeferral_++ == 0) {
            s.deferredEvent_ = event;
        }
    }

    ~ValueChangedDeferral() {
        auto &s = *control_->storage_;
        if (--s.valueChangedDeferral_ > 0) {
            return;
        }
        while (s.pendingValueChanges_ > 0) {
            --s.pendingValueChanges_;
            control_->sendValueChanged();
        }
        s.deferredEvent_ = nullptr;
    }

    ValueChangedDeferral(const ValueChangedDeferral &) = delete;

    ValueChangedDeferral &operator=(const ValueChangedDeferral &) = delete;

    private:
    std::shared_ptr<SegmentedControl> control_;
};

SegmentedControl::SegmentedControl() : storage_(std::make_unique<Storage>()) {
    layer()->setName("SegmentedControl");
    setClipsToBounds(true);
    // The pointer interaction is enabled unless the style provider disables pointer effects
    // (UISegmentedControlDefaultStyleProvider: NO).
    enablePointerInteractionWhenCreated();
}

namespace {
constexpr double selectionIndicatorInset = 2;
constexpr double dividerWidth = 0;
constexpr const char *segmentIdentifierPrefix = "uiui.segmentedControl.segment.";

std::optional<std::pair<size_t, bool>> parseSegmentIdentifier(const std::string &identifier) {
    const std::string prefix = segmentIdentifierPrefix;
    if (identifier.rfind(prefix, 0) != 0) {
        return std::nullopt;
    }
    const auto rest = identifier.substr(prefix.size());
    const auto dot = rest.find('.');
    if (dot == std::string::npos) {
        return std::nullopt;
    }
    try {
        return std::pair<size_t, bool>{std::stoul(rest.substr(0, dot)), rest.substr(dot + 1) == "1"};
    } catch (...) {
        return std::nullopt;
    }
}
} // namespace

std::shared_ptr<PointerRegion> SegmentedControl::pointerInteractionRegionForRequest(
    PointerInteraction &,
    const PointerRegionRequest &request,
    const std::shared_ptr<PointerRegion> &defaultRegion
) {
    const auto &s = *storage_;
    // UIKit
    // returns the default region.
    if (s.selectionIndicatorDragged_) {
        return defaultRegion;
    }
    if (!isEnabled()) {
        return nullptr;
    }
    const auto index = closestSegmentIndexAtPoint(request.location);
    if (!index || *index >= s.frames_.size() || !s.content_) {
        return nullptr;
    }
    // UiUi's segment views never take touches (the control tracks them), so the control's and segment's
    // enabled flags stand for it.
    const auto &views = s.content_->segmentViews();
    if (*index < views.size() && !views[*index]->segment().enabled) {
        return nullptr;
    }
    const auto frame = detail::pointerInteraction::insetRect(s.frames_[*index], -1, 0);
    const bool selected = s.selectedSegment_ == index;
    return PointerRegion::regionWithRect(
        frame, std::string(segmentIdentifierPrefix) + std::to_string(*index) + (selected ? ".1" : ".0")
    );
}

// Entering a segment's region sets _hoveredSegment and schedules -hoverOnSegment: on the animator.
void SegmentedControl::pointerInteractionWillEnterRegion(
    PointerInteraction &, const std::shared_ptr<PointerRegion> &region, PointerInteractionAnimator &animator
) {
    const auto parsed = region ? parseSegmentIdentifier(region->identifier()) : std::nullopt;
    if (!parsed) {
        return;
    }
    const size_t index = parsed->first;
    storage_->hoveredSegment_ = index;
    std::weak_ptr<SegmentedControl> weak = std::static_pointer_cast<SegmentedControl>(shared_from_this());
    animator.addAnimations([weak, index] {
        if (const auto control = weak.lock()) {
            control->hoverOnSegment(index);
            control->updatePointerPlatters();
        }
    });
}

// Leaving the hovered segment's region clears _hoveredSegment; the selected segment keeps its per-segment
// indicator while animating hover-out until the exit finishes, while an unselected segment clears hover
// in the exit animation.
void SegmentedControl::pointerInteractionWillExitRegion(
    PointerInteraction &, const std::shared_ptr<PointerRegion> &region, PointerInteractionAnimator &animator
) {
    const auto parsed = region ? parseSegmentIdentifier(region->identifier()) : std::nullopt;
    if (!parsed) {
        return;
    }
    const size_t index = parsed->first;
    if (storage_->hoveredSegment_ == index) {
        storage_->hoveredSegment_.reset();
    }
    std::weak_ptr<SegmentedControl> weak = std::static_pointer_cast<SegmentedControl>(shared_from_this());
    if (storage_->selectedSegment_ == index) {
        animator.addAnimations([weak] {
            if (const auto control = weak.lock()) {
                control->storage_->animatingHoverOut_ = true;
            }
        });
        animator.addCompletion([weak, index](bool finished) {
            if (const auto control = weak.lock()) {
                control->storage_->animatingHoverOut_ = false;
                if (finished && control->storage_->hoveredSegment_ != index) {
                    control->hoverOffSegment(index);
                }
            }
        });
    } else {
        animator.addAnimations([weak, index] {
            if (const auto control = weak.lock()) {
                control->hoverOffSegment(index);
            }
        });
    }
}

std::optional<PointerStyle> SegmentedControl::pointerInteractionStyleForRegion(
    PointerInteraction &, const std::shared_ptr<PointerRegion> &region
) {
    using namespace detail::pointerInteraction;
    const auto &s = *storage_;
    const auto parsed = region ? parseSegmentIdentifier(region->identifier()) : std::nullopt;
    if (!parsed) {
        return PointerStyle::hiddenPointerStyle();
    }
    const size_t index = parsed->first;
    if (!s.content_ || index >= s.frames_.size() || index >= s.content_->segmentViews().size()) {
        return std::nullopt;
    }
    const auto segment = s.content_->segmentViews()[index];
    const auto self = std::static_pointer_cast<SegmentedControl>(shared_from_this());
    const bool selected = s.selectedSegment_ == index;
    const auto rect = bounds();
    // The control's corner radius (half its height, as the control draws it), less the indicator's inset for
    // the selected segment.
    const double cornerRadius = rect.size.height * 0.5 - (selected ? selectionIndicatorInset : 0);
    auto frame = s.frames_[index];
    if (selected) {
        const auto inset = insetRect(frame, selectionIndicatorInset, selectionIndicatorInset);
        auto container = superview();
        if (container && container->clipsToBounds() && container->superview()) {
            container = container->superview();
        }
        // A UIVisualEffectView superview is skipped as well; UiUi's visual effect views are not distinguished
        // here.
        if (!container) {
            return std::nullopt;
        }
        PreviewTarget target;
        target.container = container;
        target.center = convertPoint(*this, rectCenter(frame), container).value_or(ipr::Point{});
        TargetedPreview preview(segment, {}, target);
        const auto shapeRect = convertRect(*this, inset, container).value_or(inset);
        return PointerStyle::styleWithEffect(
            std::make_shared<detail::segmentedControl::SegmentedControlPointerLiftEffect>(preview),
            PointerShape::shapeWithRoundedRect(shapeRect, cornerRadius)
        );
    }
    double minX = INFINITY;
    double maxX = -INFINITY;
    for (const auto &other : s.frames_) {
        minX = std::min(minX, other.origin.x);
        maxX = std::max(maxX, other.origin.x);
    }
    int position = 1;
    if (s.frames_.size() == 1) {
        position = 3;
    } else if (frame.origin.x == minX) {
        position = 0;
    } else if (frame.origin.x == maxX) {
        position = 2;
    }
    double dx = 0;
    if (position == 3) {
        dx = selectionIndicatorInset;
    } else if (position == 2) {
        frame.origin.x -= dividerWidth;
        frame.size.width -= selectionIndicatorInset - dividerWidth;
    } else if (position == 0) {
        frame.origin.x += selectionIndicatorInset;
        frame.size.width -= selectionIndicatorInset - dividerWidth;
    } else {
        dx = -dividerWidth;
    }
    const auto adjusted = insetRect(frame, dx, selectionIndicatorInset);
    TargetedPreview preview(segment);
    const auto container = preview.container();
    if (!container) {
        return std::nullopt;
    }
    // UIKit's segment is the control's subview, so the shape, converted to the control, is in the preview's
    // container; UiUi's segments are in a content view, into whose coordinates the shape is converted.
    const auto shapeRect = convertRect(*this, adjusted, container).value_or(adjusted);
    return PointerStyle::styleWithEffect(
        std::make_shared<detail::segmentedControl::SegmentedControlPointerHighlightEffect>(preview),
        PointerShape::shapeWithRoundedRect(shapeRect, cornerRadius)
    );
}

SegmentedControl::~SegmentedControl() = default;

void SegmentedControl::ensureSubviews() {
    auto &s = *storage_;
    if (s.wrapper_) {
        return;
    }
    s.background_ = std::make_shared<View>();
    s.background_->layer()->setName("SegmentedControlBackground");
    // UISegmentedControl's track image is tertiarySystemFill.
    s.background_->setBackgroundColor(Color::tertiarySystemFill());
    s.background_->setClipsToBounds(true);
    s.background_->setUserInteractionEnabled(false);
    addSubview(s.background_);
    s.wrapper_ = std::make_shared<View>();
    s.wrapper_->layer()->setName("SegmentedControlWrapper");
    s.wrapper_->setUserInteractionEnabled(false);
    addSubview(s.wrapper_);
    s.content_ = std::make_shared<detail::segmentedControl::ContentView>();
    s.wrapper_->addSubview(s.content_);
    s.lens_ = std::make_shared<LiquidLensView>(LiquidLensStyle::Large);
    s.lens_->setRestingBackgroundColor(detail::controlForegroundColor());
    s.lens_->setWarpsContentBelow(true);
    s.lens_->setHidden(true);
    s.wrapper_->addSubview(s.lens_);
    s.content_->setSegments({});
    s.lens_->setLiftedContent(s.content_->contentSource());
    s.lens_->setContentCutoutContainer(s.content_->layer());
    updateSegments();
}

std::vector<Segment> SegmentedControl::segments() const {
    return storage_->segments_;
}

size_t SegmentedControl::numberOfSegments() const {
    return storage_->segments_.size();
}

void SegmentedControl::setSegments(std::vector<Segment> segments) {
    for (const auto &segment : segments) {
        validateSegment(segment);
    }
    resetTracking();
    storage_->selectedSegment_.reset();
    storage_->segments_ = std::move(segments);
    updateSegments();
}

void SegmentedControl::insertSegment(Segment segment, size_t index) {
    validateSegment(segment);
    auto &s = *storage_;
    if (index > s.segments_.size()) {
        throw std::out_of_range("Segment insertion index is out of range");
    }
    resetTracking();
    s.segments_.insert(s.segments_.begin() + index, std::move(segment));
    if (s.selectedSegment_ && *s.selectedSegment_ >= index) {
        ++*s.selectedSegment_;
    }
    updateSegments();
}

void SegmentedControl::removeSegment(size_t index) {
    auto &s = *storage_;
    if (index >= s.segments_.size()) {
        throw std::out_of_range("Segment removal index is out of range");
    }
    resetTracking();
    s.segments_.erase(s.segments_.begin() + index);
    if (s.selectedSegment_ == index) {
        s.selectedSegment_.reset();
    } else if (s.selectedSegment_ && *s.selectedSegment_ > index) {
        --*s.selectedSegment_;
    }
    updateSegments();
}

void SegmentedControl::removeAllSegments() {
    setSegments({});
}

void SegmentedControl::setTitle(std::string title, size_t index) {
    auto &segment = storage_->segments_.at(index);
    segment.title = std::move(title);
    segment.image.reset();
    updateSegments();
}

void SegmentedControl::setImage(std::shared_ptr<const Image> image, size_t index) {
    storage_->segments_.at(index).image = std::move(image);
    updateSegments();
}

void SegmentedControl::setSegmentEnabled(bool enabled, size_t index) {
    storage_->segments_.at(index).enabled = enabled;
    updateSegments();
    // Disabling the selected segment clears the selection.
    if (!enabled && storage_->selectedSegment_ == index) {
        setSelectedSegmentIndex(std::nullopt, false, false);
        setNeedsLayout();
        layoutIfNeeded();
    }
}

void SegmentedControl::setWidth(double width, size_t index) {
    auto segment = storage_->segments_.at(index);
    segment.width = width;
    validateSegment(segment);
    storage_->segments_[index].width = width;
    updateSegments();
}

void SegmentedControl::updateSegments() {
    auto &s = *storage_;
    resetTracking();
    ensureSubviews();
    s.hoveredSegment_.reset();
    s.animatingHoverOut_ = false;
    s.lensAnimating_ = false;
    s.content_->setSegments(s.segments_);
    const auto &views = s.content_->segmentViews();
    for (size_t index = 0; index < views.size(); ++index) {
        views[index]->setMomentary(s.momentary_);
        views[index]->setControlEnabled(isEnabled());
        views[index]->setSelected(s.selectedSegment_ == index);
    }
    s.frames_.clear();
    s.selectionIndicatorSegment_.reset();
    s.indicatorVisible_ = false;
    invalidatePointerInteraction();
    updateAppearance();
    setNeedsLayout();
    layoutIfNeeded();
}

std::optional<size_t> SegmentedControl::selectedSegmentIndex() const {
    return storage_->selectedSegment_;
}

void SegmentedControl::setSelectedSegmentIndex(std::optional<size_t> index, bool animated) {
    auto &s = *storage_;
    if (index && *index >= s.segments_.size()) {
        throw std::out_of_range("Selected segment index is out of range");
    }
    ensureSubviews();
    layoutIfNeeded();
    const bool disabled = s.animationsDisabled_;
    s.animationsDisabled_ = disabled || !animated;
    setSelectedSegmentIndex(index, false, false);
    setNeedsLayout();
    layoutIfNeeded();
    s.animationsDisabled_ = disabled;
}

bool SegmentedControl::isMomentary() const {
    return storage_->momentary_;
}

void SegmentedControl::setMomentary(bool momentary) {
    auto &s = *storage_;
    if (s.momentary_ == momentary) {
        return;
    }
    resetTracking();
    s.momentary_ = momentary;
    if (s.content_) {
        for (const auto &view : s.content_->segmentViews()) {
            view->setMomentary(momentary);
        }
    }
    setNeedsLayout();
}

bool SegmentedControl::apportionsSegmentWidthsByContent() const {
    return storage_->byContent_;
}

void SegmentedControl::setApportionsSegmentWidthsByContent(bool enabled) {
    if (storage_->byContent_ != enabled) {
        storage_->byContent_ = enabled;
        updateSegments();
    }
}

// UISegmentedControl lays its segments out in the effective layout direction; a change of the
// attribute or of the layout direction trait places them again.
void SegmentedControl::setSemanticContentAttribute(SemanticContentAttribute attribute) {
    const bool previous = isRightToLeft();
    Control::setSemanticContentAttribute(attribute);
    if (isRightToLeft() != previous) {
        updateSegments();
    }
}

void SegmentedControl::traitCollectionDidChange(const TraitCollection &previous) {
    Control::traitCollectionDidChange(previous);
    if (View::userInterfaceLayoutDirection(semanticContentAttribute(), previous.layoutDirection) !=
        effectiveUserInterfaceLayoutDirection()) {
        updateSegments();
    }
}

std::optional<size_t> SegmentedControl::highlightedSegmentIndex() const {
    const auto &s = *storage_;
    if (!s.highlightedSegment_ || !s.content_) {
        return std::nullopt;
    }
    const auto &views = s.content_->segmentViews();
    if (*s.highlightedSegment_ >= views.size() || !views[*s.highlightedSegment_]->isHighlighted()) {
        return std::nullopt;
    }
    return s.highlightedSegment_;
}

std::vector<ipr::Rect> SegmentedControl::segmentFrames() const {
    auto frames = storage_->frames_;
    for (auto &frame : frames) {
        frame.origin.x += bounds().origin.x;
        frame.origin.y += bounds().origin.y;
    }
    return frames;
}

std::shared_ptr<LiquidLensView> SegmentedControl::liquidLensView() const {
    return storage_->lens_;
}

ipr::Size SegmentedControl::sizeThatFits(ipr::Size) const {
    const auto &s = *storage_;
    double widest = 0;
    for (const auto &segment : s.segments_) {
        if (segment.width == 0) {
            widest = std::max(widest, naturalWidth(segment));
        }
    }
    double width = 0;
    for (const auto &segment : s.segments_) {
        width += segment.width > 0 ? segment.width : (s.byContent_ ? naturalWidth(segment) : widest);
    }
    return {width, 32};
}

void SegmentedControl::layoutSubviews() {
    ensureSubviews();
    auto &s = *storage_;
    const auto rect = bounds();
    layer()->setCornerRadius(rect.size.height / 2);
    s.background_->setFrame(rect);
    s.background_->layer()->setCornerRadius(rect.size.height / 2);
    s.wrapper_->setFrame(rect);
    const ipr::Rect local{0, 0, rect.size.width, rect.size.height};
    s.content_->setFrame(local);
    s.lens_->setFrame(local);
    const size_t count = s.segments_.size();
    // Segments are laid out in physical order: logical order reversed for right-to-left layout.
    std::vector<size_t> physical(count);
    for (size_t position = 0; position < count; ++position) {
        physical[position] = isRightToLeft() ? count - 1 - position : position;
    }
    double remaining = rect.size.width;
    double automatic = 0;
    double idealSum = 0;
    for (const auto &segment : s.segments_) {
        if (segment.width > 0) {
            remaining -= segment.width;
        } else {
            automatic += 1;
            idealSum += naturalWidth(segment);
        }
    }
    remaining = std::max(0.0, remaining);
    // Automatic widths are whole points. Equal widths carry the previous segment's rounding into
    // the next floor and the physically last segment rounds up; content widths floor all but the
    // physically last, which rounds up.
    std::vector<double> widths(count);
    const double equal = automatic > 0 ? remaining / automatic : 0;
    const double ratio = idealSum > 0 ? remaining / idealSum : 0;
    double carry = 0;
    for (size_t position = 0; position < count; ++position) {
        const auto &segment = s.segments_[physical[position]];
        const bool last = position + 1 == count;
        if (segment.width > 0) {
            widths[position] = segment.width;
        } else if (s.byContent_) {
            const double width = ratio * naturalWidth(segment);
            widths[position] = last ? std::ceil(width) : std::floor(width);
        } else {
            widths[position] = last ? std::ceil(equal + carry) : std::floor(equal + carry);
            carry = equal - widths[position];
        }
    }
    s.frames_.assign(count, {});
    double x = 0;
    for (size_t position = 0; position < count; ++position) {
        const double right = std::floor(x + widths[position]);
        s.frames_[physical[position]] = {x, 0, std::max(0.0, right - x), std::max(0.0, rect.size.height)};
        x = right;
    }
    s.content_->layoutSegments(s.frames_);
    updateSelectionIndicator();
    updateAppearance();
}

void SegmentedControl::updateAppearance() {
    auto &s = *storage_;
    if (!s.lens_) {
        return;
    }
    s.background_->setHidden(s.segments_.empty());
    s.background_->setAlpha(isEnabled() ? 1 : 0.5);
    s.wrapper_->setAlpha(isEnabled() ? 1 : 0.5);
    if (s.lens_->isHidden() == s.indicatorVisible_) {
        s.lens_->setHidden(!s.indicatorVisible_);
    }
    if (s.indicatorVisible_) {
        const ipr::Size size{std::max(0.0, s.width_.value), std::max(0.0, s.height_.value)};
        // The selection view's bounds are the whole lens geometry: its lifted size is set alongside
        // the lens's own lift, so the lens is given one size.
        // The lens's -bounds is the size last set alongside its lift, while the size shown animates.
        s.lens_->setModelSize(ipr::Size{std::max(0.0, s.width_.target), std::max(0.0, s.height_.target)});
        s.lens_->setLensGeometry({s.centerX_.value, bounds().size.height / 2}, size, size);
    }
    updatePointerPlatters();
}

std::optional<size_t> SegmentedControl::closestSegmentIndexAtPoint(ipr::Point point) const {
    const auto &s = *storage_;
    point.x -= bounds().origin.x;
    point.y -= bounds().origin.y;
    // The first segment containing the point; otherwise the nearest, starting from a million-point
    // distance.
    std::optional<size_t> closest;
    double distance = 1000000;
    for (size_t index = 0; index < s.frames_.size(); ++index) {
        const auto rect = s.frames_[index];
        if (point.x >= rect.origin.x && point.x < rect.origin.x + rect.size.width &&
            point.y >= rect.origin.y && point.y < rect.origin.y + rect.size.height) {
            return index;
        }
        const double dx = std::max({rect.origin.x - point.x, 0.0, point.x - rect.origin.x - rect.size.width});
        const double dy =
            std::max({rect.origin.y - point.y, 0.0, point.y - rect.origin.y - rect.size.height});
        const double candidate = std::sqrt(dx * dx + dy * dy);
        if (distance > candidate) {
            distance = candidate;
            closest = index;
        }
    }
    return closest;
}

bool SegmentedControl::pointMostlyInside(ipr::Point point) const {
    const auto rect = bounds();
    return point.x >= rect.origin.x - mostlyInsideMargin && point.y >= rect.origin.y - mostlyInsideMargin &&
           point.x < rect.origin.x + rect.size.width + mostlyInsideMargin &&
           point.y < rect.origin.y + rect.size.height + mostlyInsideMargin;
}

bool SegmentedControl::disableSlidingControl() const {
    // Momentary controls (and, in UIKit, reduced motion or a custom background image) show a
    // per-segment indicator instead of the sliding lens.
    return storage_->momentary_;
}

std::optional<size_t> SegmentedControl::segmentIndexToHighlight(bool &highlight) const {
    const auto &s = *storage_;
    if (disableSlidingControl()) {
        highlight = false;
        return std::nullopt;
    }
    // The phone provider does not animate highlighted selection by default, so only a dragged
    // indicator follows the highlighted segment.
    if (s.selectionIndicatorDragged_ && s.highlightedSegment_) {
        highlight = true;
        return s.highlightedSegment_;
    }
    highlight = false;
    return s.selectedSegment_;
}

void SegmentedControl::updateSelectionIndicator() {
    auto &s = *storage_;
    if (!s.lens_) {
        return;
    }
    bool highlight = false;
    const auto index = segmentIndexToHighlight(highlight);
    // Animates when UIView animations are enabled and the control is in a window; hides the control's
    // indicator when the target segment is unchanged, hovered and not animating its selection indicator.
    bool shouldAnimate =
        !s.animationsDisabled_ && detail::ViewAnimationState::areAnimationsEnabled() && window() != nullptr;
    const auto previous = s.selectionIndicatorSegment_;
    s.selectionIndicatorSegment_ = index;
    const auto &views = s.content_->segmentViews();
    if (!s.selectionIndicatorDragged_) {
        if (!s.tracking_ && s.highlightedSegment_) {
            if (*s.highlightedSegment_ < views.size()) {
                views[*s.highlightedSegment_]->setSelectionIndicatorDragged(false);
                views[*s.highlightedSegment_]->setHighlighted(false);
            }
            s.highlightedSegment_.reset();
        }
        for (const auto &view : views) {
            view->setSelectionIndicatorDragged(false);
        }
    }
    if (!index || *index >= s.frames_.size() || *index >= views.size() || s.frames_[*index].size.width <= 0 ||
        s.frames_[*index].size.height <= 0 ||
        (index == previous && views[*index]->isHovered() &&
         !views[*index]->isAnimatingSelectionIndicator())) {
        s.indicatorVisible_ = false;
        s.lensAnimating_ = false;
        for (const auto &view : views) {
            view->setAnimatingSelectionIndicator(false);
        }
        updateAppearance();
        return;
    }
    if (!s.indicatorVisible_) {
        if (shouldAnimate && previous && *previous < s.frames_.size() && index != previous) {
            insertSelectionViewForSegment(*previous);
        } else {
            insertSelectionViewForSegment(*index);
            shouldAnimate = false;
        }
    }
    updateSelectionToSegment(*index, highlight, shouldAnimate, index == previous);
}

void SegmentedControl::insertSelectionViewForSegment(size_t index) {
    auto &s = *storage_;
    const auto frame = s.frames_[index];
    s.indicatorVisible_ = true;
    s.centerX_.snap(frame.origin.x + frame.size.width / 2);
    s.width_.snap(std::max(0.0, frame.size.width - 4));
    s.height_.snap(std::max(0.0, frame.size.height - 4));
    updateAppearance();
}

void SegmentedControl::setIndicatorSize(
    ipr::Size size, const std::optional<LiquidLensSpring> &spring, bool smoothDraggedWidth
) {
    auto &s = *storage_;
    if (spring && window()) {
        s.width_.animate(size.width, spring->response, spring->dampingRatio, spring->retargetImpulse);
        s.height_.animate(size.height, spring->response, spring->dampingRatio, spring->retargetImpulse);
        if (!hasPendingAnimations()) {
            s.timestamp_.reset();
        }
        setNeedsAnimationUpdate();
    } else {
        if (smoothDraggedWidth && window()) {
            // Smoothly retarget the lifted lens width with a critically damped 0.25-response spring
            // when dragging across segments of different widths, preserving current value and velocity.
            s.width_.animate(size.width, 0.25, 1, 0);
            if (!hasPendingAnimations()) {
                s.timestamp_.reset();
            }
            setNeedsAnimationUpdate();
        } else {
            s.width_.assign(size.width);
        }
        s.height_.assign(size.height);
    }
    updateAppearance();
}

void SegmentedControl::updateSelectionToSegment(
    size_t index, bool highlight, bool shouldAnimate, bool sameSegment
) {
    auto &s = *storage_;
    const auto frame = s.frames_[index];
    double x = frame.origin.x + frame.size.width / 2;
    if (s.selectionIndicatorDragged_ && s.initiallyDraggedSegment_ &&
        *s.initiallyDraggedSegment_ < s.frames_.size()) {
        // Free sliding follows the finger from the initially dragged segment's center. Past the
        // physically first or last segment's center the excess is rubber-banded; a sole segment keeps
        // its center.
        const auto initial = s.frames_[*s.initiallyDraggedSegment_];
        const double dragged = initial.origin.x + initial.size.width / 2 + s.draggedSegmentOffset_;
        double first = std::numeric_limits<double>::infinity();
        double last = -first;
        for (const auto &candidate : s.frames_) {
            first = std::min(first, candidate.origin.x);
            last = std::max(last, candidate.origin.x);
        }
        const bool isFirst = frame.origin.x == first;
        const bool isLast = frame.origin.x == last;
        if (isFirst && isLast) {
            // Sole segment.
        } else if (isLast) {
            const double anchor = std::min(x, dragged);
            x = anchor + (1 - 1 / ((dragged - anchor) / 12 * 0.55 + 1)) * 12;
        } else if (isFirst) {
            const double anchor = std::max(x, dragged);
            x = anchor - (1 - 1 / ((dragged - anchor) / 12 * -0.55 + 1)) * 12;
        } else {
            x = dragged;
        }
    }
    // The resting bounds are the segment inset by two points (_selectionFrameForBounds:...); lifting
    // insets them by -12 and -8 points.
    const ipr::Size resting{std::max(0.0, frame.size.width - 4), std::max(0.0, frame.size.height - 4)};
    const ipr::Size lifted{resting.width + 24, resting.height + 16};
    std::weak_ptr<SegmentedControl> weak = std::static_pointer_cast<SegmentedControl>(shared_from_this());
    const auto alongside = [weak](ipr::Size size, bool smoothDraggedWidth = false) {
        return [weak, size, smoothDraggedWidth](const std::optional<LiquidLensSpring> &spring) {
            if (const auto control = weak.lock()) {
                control->setIndicatorSize(size, spring, smoothDraggedWidth);
            }
        };
    };
    if (highlight) {
        const bool smoothDraggedWidth = s.selectionIndicatorDragged_ && s.lens_->isLifted() && !sameSegment &&
                                        shouldAnimate && lifted.width != s.width_.target &&
                                        detail::ViewAnimationState::areAnimationsEnabled();
        s.lens_->setLifted(true, shouldAnimate, alongside(lifted, smoothDraggedWidth));
    } else {
        // Touch end commits a different segment by lifting the lens and lowering it again: the
        // lowering waits out the lens's hang time.
        if (s.endingTouch_ && !s.lens_->isLifted() && !sameSegment) {
            s.lens_->setLifted(true, shouldAnimate, alongside(lifted));
        }
        s.lens_->setLifted(false, shouldAnimate, alongside(resting));
    }
    if (!shouldAnimate) {
        // A running center animation is retargeted; otherwise the center changes immediately.
        if (s.centerX_.isSettled()) {
            s.centerX_.snap(x);
        } else {
            s.centerX_.target = x;
        }
    } else {
        s.centerX_.animate(
            x, s.selectionIndicatorDragged_ ? draggedCenterResponse : centerResponse, centerDampingRatio, 0
        );
        if (!hasPendingAnimations()) {
            s.timestamp_.reset();
        }
        setNeedsAnimationUpdate();
    }
    const auto &views = s.content_->segmentViews();
    const bool lensActive = !highlight && window() != nullptr &&
                            (s.lens_->hasPendingAnimations() || !s.centerX_.isSettled() ||
                             !s.width_.isSettled() || !s.height_.isSettled());
    if (lensActive) {
        s.lensAnimating_ = true;
        if (index < views.size()) {
            views[index]->setAnimatingSelectionIndicator(true);
        }
        setNeedsAnimationUpdate();
    } else if (highlight) {
        s.lensAnimating_ = false;
        for (const auto &view : views) {
            view->setAnimatingSelectionIndicator(false);
        }
    }
    updateAppearance();
}

void SegmentedControl::setSelectedSegmentIndex(std::optional<size_t> index, bool notify, bool animate) {
    auto &s = *storage_;
    if (index && *index >= s.segments_.size()) {
        return;
    }
    if (index == s.selectedSegment_) {
        // Reselection notifies only with the private always-emit flag, which UiUi does not have.
        return;
    }
    ensureSubviews();
    // UiUi animations advance with the window's display updates, so a control outside a window, or
    // one asked to lay out without animation, changes at once.
    const bool animates = animate && !s.animationsDisabled_ && window();
    if (animates && !disableSlidingControl() && index && *index < s.content_->segmentViews().size()) {
        s.content_->segmentViews()[*index]->setAnimatingSelectionIndicator(true);
    }
    // The selection block: the previous and the new segment change selection, and with animation display
    // their content at once so it animates with the selection.
    const auto selection = [this, index, animates] {
        auto &s = *storage_;
        if (s.selectedSegment_ && *s.selectedSegment_ < s.content_->segmentViews().size()) {
            setSelected(false, *s.selectedSegment_, animates);
        }
        s.selectedSegment_ = index;
        if (index) {
            setSelected(true, *index, animates);
        }
    };
    if (animates) {
        // +animateWithDuration:.2 delay:0 options:327685 (curve 5, begin from the current state,
        // lay out subviews).
        View::animate(selectionAnimationDuration, 0, AnimationOptions(AnimationCurve::Default), selection);
    } else {
        selection();
        // Without animation the pointer interaction asks for its region again at once.
        invalidatePointerInteraction();
    }
    if (notify && (!s.momentary_ || s.selectedSegment_)) {
        emitValueChanged();
    }
    if (!disableSlidingControl()) {
        setNeedsLayout();
    }
}

void SegmentedControl::setSelected(bool selected, size_t index, bool forceInfoDisplay) {
    auto &s = *storage_;
    const auto &view = s.content_->segmentViews()[index];
    if (!selected) {
        view->setAnimatingSelectionIndicator(false);
    }
    view->setSelectionIndicatorDragged(s.selectionIndicatorDragged_);
    view->setSelected(selected);
    if (forceInfoDisplay) {
        view->forceInfoDisplay();
    }
}

void SegmentedControl::emitValueChanged() {
    auto &s = *storage_;
    if (s.valueChangedDeferral_ > 0) {
        ++s.pendingValueChanges_;
        return;
    }
    sendValueChanged();
}

void SegmentedControl::sendValueChanged() {
    sendActionsForEvents(ControlEvent::ValueChanged, storage_->deferredEvent_);
}

void SegmentedControl::clearSelectedSegment() {
    if (storage_->momentary_) {
        setSelectedSegmentIndex(std::nullopt, false);
    }
}

void SegmentedControl::highlightSegment(std::optional<size_t> index) {
    auto &s = *storage_;
    if (s.highlightedSegment_ == index) {
        return;
    }
    if (s.highlightedSegment_) {
        setHighlightedSegmentHighlighted(false);
    }
    s.highlightedSegment_ = index;
    if (index) {
        setHighlightedSegmentHighlighted(true);
    }
    updateSelectionIndicator();
}

void SegmentedControl::setHighlightedSegmentHighlighted(bool highlighted) {
    auto &s = *storage_;
    const auto &views = s.content_->segmentViews();
    if (s.highlightedSegment_ && *s.highlightedSegment_ < views.size()) {
        const auto &view = views[*s.highlightedSegment_];
        view->setSelectionIndicatorDragged(s.selectionIndicatorDragged_);
        view->setHighlighted(highlighted);
    }
    updateSelectionIndicator();
}

void SegmentedControl::setHoverOnSegment(std::optional<size_t> index, bool hovered) {
    auto &s = *storage_;
    if (!s.tracking_ && !s.selectionIndicatorDragged_ && s.highlightedSegment_) {
        highlightSegment(std::nullopt);
    }
    if (index && s.content_) {
        const auto &views = s.content_->segmentViews();
        if (*index < views.size()) {
            views[*index]->setHovered(hovered);
        }
    }
    if (index == s.selectedSegment_) {
        updateSelectionIndicator();
    }
}

void SegmentedControl::hoverOnSegment(size_t index) {
    setHoverOnSegment(index, true);
}

void SegmentedControl::hoverOffSegment(size_t index) {
    setHoverOnSegment(index, false);
}

// Once the control's selection indicator settles, invalidates the pointer interaction and hands a hovered
// selected segment back to its per-segment selection indicator.
void SegmentedControl::animationDidStop(bool) {
    auto &s = *storage_;
    s.lensAnimating_ = false;
    invalidatePointerInteraction();
    if (!s.content_) {
        return;
    }
    const auto &views = s.content_->segmentViews();
    if (s.selectedSegment_ && *s.selectedSegment_ < views.size()) {
        const auto &segment = views[*s.selectedSegment_];
        if (segment->isAnimatingSelectionIndicator() && segment->isHovered()) {
            s.indicatorVisible_ = false;
        }
    }
    for (const auto &view : views) {
        view->setAnimatingSelectionIndicator(false);
    }
}

void SegmentedControl::updatePointerPlatters() {
    const auto &s = *storage_;
    if (!s.content_) {
        return;
    }
    const auto arbiter = detail::PointerArbiter::arbiterForView(*this);
    if (!arbiter) {
        return;
    }
    const auto &views = s.content_->segmentViews();
    for (const auto &effect : arbiter->contentEffectManager().effects()) {
        const auto platter = effect ? effect->platterView() : nullptr;
        if (!platter) {
            continue;
        }
        const auto target = platter->targetedPreview().view();
        if (!target) {
            continue;
        }
        std::optional<size_t> matched;
        for (size_t index = 0; index < views.size(); ++index) {
            if (views[index] == target) {
                matched = index;
                break;
            }
        }
        if (!matched) {
            continue;
        }
        const bool conflictsWithLens =
            s.indicatorVisible_ &&
            (s.selectionIndicatorDragged_ || s.lensAnimating_ || s.selectionIndicatorSegment_ == matched);
        platter->setPortalSuppressed(conflictsWithLens);
    }
}

void SegmentedControl::tapSegmentAtPoint(ipr::Point point, bool touchDown, double deliveryTime) {
    auto &s = *storage_;
    const auto index = closestSegmentIndexAtPoint(point);
    if (!index) {
        return;
    }
    if (!s.segments_[*index].enabled) {
        // A disabled segment ends tracking without touching highlight or indicator state. Clear the drag
        // anchor alongside selectionIndicatorDragged_ so a subsequent non-drag _updateSelectionIndicator
        // pass does not offset the resting selection indicator from its segment center.
        s.tracking_ = false;
        s.selectionIndicatorDragged_ = false;
        s.initiallyDraggedSegment_.reset();
        s.draggedSegmentOffset_ = 0;
        return;
    }
    if (!s.tracking_) {
        // Momentary: select and notify on touch down, then clear after .2 seconds from delivery. Each
        // touch schedules its own clear; none is cancelled.
        s.selectionIndicatorDragged_ = false;
        s.initiallyDraggedSegment_.reset();
        s.draggedSegmentOffset_ = 0;
        setSelectedSegmentIndex(index, true, true);
        if (s.momentary_) {
            s.momentaryDeadlines_.push_back(deliveryTime + momentaryClearDelay);
            if (!hasPendingAnimations()) {
                s.timestamp_.reset();
            }
            setNeedsAnimationUpdate();
        }
        return;
    }
    // The phone provider animates sliding selection. A touch that begins on the selected segment drags the
    // indicator freely from that segment.
    if (touchDown && !disableSlidingControl()) {
        s.selectionIndicatorDragged_ = s.selectedSegment_ == index;
        if (s.selectedSegment_ == index) {
            s.initiallyDraggedSegment_ = index;
            s.draggedSegmentOffset_ = 0;
        } else {
            s.initiallyDraggedSegment_.reset();
        }
        // A press while the pointer hovers a segment asks the pointer interaction for its region again and
        // clears hover on the selected segment so the control's lens takes over at rest before lifting.
        if (s.hoveredSegment_) {
            invalidatePointerInteraction();
            setHoverOnSegment(s.selectedSegment_, false);
        }
    }
    if (s.highlightedSegment_ == index) {
        setHighlightedSegmentHighlighted(true);
    } else {
        // Leaving the hovered segment's highlight asks for the pointer's region again.
        if (s.hoveredSegment_ == s.highlightedSegment_) {
            invalidatePointerInteraction();
        }
        highlightSegment(index);
    }
}

void SegmentedControl::trackingBegan(ipr::Point point, double deliveryTime) {
    layoutIfNeeded();
    auto &s = *storage_;
    // Momentary controls do not track.
    s.tracking_ = !s.momentary_;
    tapSegmentAtPoint(point, true, deliveryTime);
}

void SegmentedControl::trackingMoved(ipr::Point point, ipr::Point previousPoint) {
    auto &s = *storage_;
    if (!s.tracking_) {
        return;
    }
    if (s.initiallyDraggedSegment_) {
        s.draggedSegmentOffset_ += point.x - previousPoint.x;
    }
    if (s.selectionIndicatorDragged_ || pointMostlyInside(point)) {
        tapSegmentAtPoint(point, false, 0);
    } else {
        setHighlightedSegmentHighlighted(false);
    }
}

void SegmentedControl::trackingEnded(ipr::Point point) {
    auto &s = *storage_;
    if (!s.tracking_) {
        return;
    }
    const bool dragged = s.selectionIndicatorDragged_;
    s.tracking_ = false;
    s.selectionIndicatorDragged_ = false;
    s.initiallyDraggedSegment_.reset();
    s.draggedSegmentOffset_ = 0;
    if (dragged || pointMostlyInside(point)) {
        setSelectedSegmentIndex(s.highlightedSegment_, true, true);
    }
    s.endingTouch_ = true;
    highlightSegment(std::nullopt);
    s.endingTouch_ = false;
}

void SegmentedControl::trackingCancelled() {
    auto &s = *storage_;
    if (!s.tracking_) {
        return;
    }
    s.tracking_ = false;
    s.selectionIndicatorDragged_ = false;
    s.initiallyDraggedSegment_.reset();
    s.draggedSegmentOffset_ = 0;
    highlightSegment(std::nullopt);
}

void SegmentedControl::resetTracking() {
    auto &s = *storage_;
    s.tracking_ = false;
    s.selectionIndicatorDragged_ = false;
    s.initiallyDraggedSegment_.reset();
    s.draggedSegmentOffset_ = 0;
    if (s.content_) {
        highlightSegment(std::nullopt);
    } else {
        s.highlightedSegment_.reset();
    }
}

bool SegmentedControl::beginTracking(const std::shared_ptr<Touch> &touch, const Event &event) {
    const auto point = touch->locationInView(shared_from_this());
    if (!point) {
        return false;
    }
    ValueChangedDeferral deferral(*this, &event);
    trackingBegan(*point, event.deliveryTimestamp());
    return true;
}

bool SegmentedControl::continueTracking(const std::shared_ptr<Touch> &touch, const Event &event) {
    const auto self = shared_from_this();
    const auto point = touch->locationInView(self);
    const auto previous = touch->previousLocationInView(self);
    if (point && previous) {
        ValueChangedDeferral deferral(*this, &event);
        trackingMoved(*point, *previous);
    }
    return true;
}

void SegmentedControl::endTracking(const std::shared_ptr<Touch> &touch, const Event &event) {
    ValueChangedDeferral deferral(*this, &event);
    if (const auto point = touch->locationInView(shared_from_this())) {
        trackingEnded(*point);
    } else {
        trackingCancelled();
    }
}

void SegmentedControl::cancelTracking(const Event *event) {
    {
        ValueChangedDeferral deferral(*this, event);
        trackingCancelled();
    }
    Control::cancelTracking(event);
}

bool SegmentedControl::gestureRecognizerShouldBegin(const GestureRecognizer &gestureRecognizer) {
    const auto &s = *storage_;
    // Another view's single-finger single tap never begins over the control.
    if (gestureRecognizer.view().get() != this && gestureRecognizer.isGestureType(GestureType::Tap)) {
        const auto *tap = dynamic_cast<const TapGestureRecognizer *>(&gestureRecognizer);
        if (tap && tap->numberOfTouchesRequired() == 1 && tap->numberOfTapsRequired() == 1) {
            return false;
        }
    }
    const auto *pan = dynamic_cast<const PanGestureRecognizer *>(&gestureRecognizer);
    if (!gestureRecognizer.isGestureType(GestureType::Pan) || !pan || pan->minimumNumberOfTouches() > 1) {
        // A navigation back swipe waits only while a touch tracks a segment.
        if (gestureRecognizer.isGestureType(GestureType::ParallaxTransitionPan)) {
            return !s.tracking_;
        }
        return true;
    }
    // No single-finger pan, scrolling included, begins while a touch tracks a segment.
    if (s.tracking_) {
        return false;
    }
    if (s.momentary_) {
        return true;
    }
    // Otherwise a pan that starts inside the control begins only if it is not mostly horizontal.
    const auto self = shared_from_this();
    const auto location = gestureRecognizer.locationInView(self);
    if (!location || !pointInside(*location)) {
        return true;
    }
    const auto translation = pan->translationInView(self).value_or(ipr::Point{});
    return std::abs(translation.x) <= std::abs(translation.y);
}

void SegmentedControl::stateDidChange() {
    Control::stateDidChange();
    auto &s = *storage_;
    if (!isEnabled()) {
        resetTracking();
    }
    invalidatePointerInteraction();
    if (s.content_) {
        for (const auto &view : s.content_->segmentViews()) {
            view->setControlEnabled(isEnabled());
        }
    }
    updateAppearance();
}

void SegmentedControl::didMoveToWindow() {
    auto &s = *storage_;
    resetTracking();
    if (!s.momentaryDeadlines_.empty()) {
        // Without a window no display update reaches the pending clears; apply them now.
        s.momentaryDeadlines_.clear();
        clearSelectedSegment();
    }
    s.timestamp_.reset();
    s.lensAnimating_ = false;
    s.centerX_.snap(s.centerX_.target);
    s.width_.snap(s.width_.target);
    s.height_.snap(s.height_.target);
    if (s.content_) {
        for (const auto &view : s.content_->segmentViews()) {
            view->setAnimatingSelectionIndicator(false);
        }
    }
    updateAppearance();
}

bool SegmentedControl::advanceAnimations(double timestamp) {
    auto &s = *storage_;
    if (!window()) {
        s.timestamp_.reset();
        s.lensAnimating_ = false;
        return false;
    }
    // The delayed _clearSelectedSegment requests that are due, each run once.
    const auto due =
        std::erase_if(s.momentaryDeadlines_, [timestamp](double deadline) { return timestamp >= deadline; });
    for (size_t index = 0; index < due; ++index) {
        clearSelectedSegment();
    }
    bool pending = false;
    if (!s.centerX_.isSettled() || !s.width_.isSettled() || !s.height_.isSettled()) {
        if (!s.timestamp_) {
            s.timestamp_ = timestamp;
        }
        const double dt = timestamp - *s.timestamp_;
        if (dt < 0) {
            return true;
        }
        s.timestamp_ = timestamp;
        pending = s.centerX_.advance(dt);
        pending = s.width_.advance(dt) || pending;
        pending = s.height_.advance(dt) || pending;
        if (!pending) {
            s.timestamp_.reset();
        }
    } else {
        s.timestamp_.reset();
    }
    const bool lensActive = pending || (s.lens_ && s.lens_->hasPendingAnimations());
    if (s.lensAnimating_ && !lensActive) {
        animationDidStop(true);
    }
    updateAppearance();
    return lensActive || !s.momentaryDeadlines_.empty();
}
} // namespace uiui
