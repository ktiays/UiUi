//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/SegmentedControl/Internal/SegmentView.h"
#include "Source/Animation/ViewAnimation/Internal/ViewAnimationState.h"
#include "Source/Colors/Internal/ControlColors.h"
#include "Source/Views/SegmentedControl/Internal/ContentView.h"
#include "Source/Views/SegmentedControl/Internal/SegmentLabel.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Views/LiquidLens/LiquidLensView.h"
#include <algorithm>
#include <cmath>

namespace uiui::detail::segmentedControl {
void TimedValue::setTarget(double next, double animationDuration, std::optional<double> startTime) {
    if (next == target) {
        return;
    }
    target = next;
    if (animationDuration <= 0) {
        value = from = next;
        duration = 0;
        start.reset();
        return;
    }
    from = value;
    duration = animationDuration;
    start = startTime;
}

bool TimedValue::advance(double timestamp) {
    if (duration <= 0) {
        return false;
    }
    if (!start) {
        start = timestamp;
    }
    const double fraction = (timestamp - *start) / duration;
    if (fraction >= 1) {
        value = from = target;
        duration = 0;
        start.reset();
        return false;
    }
    value = from + (target - from) * ViewAnimation::progress(AnimationCurve::Default, fraction);
    return true;
}

namespace {
bool isDark(const TraitCollection &traits) {
    return traits.userInterfaceStyle == UserInterfaceStyle::Dark;
}

constexpr double hiddenSelectionScale = 0.88;

// The info view's.47-second fade (options 327684: begin from current state, curve 5).
constexpr double highlightDuration = 0.47;
} // namespace

SegmentView::SegmentView(Segment segment) : segment_(std::move(segment)) {
    setUserInteractionEnabled(false);
    setClipsToBounds(true);
    layer()->setName("SegmentView");
}

void SegmentView::setObjectValue() {
    if (info_) {
        return;
    }
    // An image segment shows a UIImageView, which draws its image as a template by default
    // (_setDefaultRenderingMode: 2); any other segment shows a UISegmentLabel.
    if (segment_.image || segment_.title.empty()) {
        info_ = std::make_shared<View>();
        info_->layer()->setName("SegmentImage");
    } else {
        title_ = std::make_shared<SegmentLabel>();
        title_->setText(segment_.title);
        title_->layer()->setName("SegmentTitle");
        info_ = title_;
    }
    info_->setUserInteractionEnabled(false);
    addSubview(info_);
}

void SegmentView::finishInitialSegmentSetup() {
    updateBackgroundAndContentViews();
}

SegmentView::~SegmentView() = default;

Color SegmentView::foregroundColor() const {
    const bool enabled = segment_.enabled || !controlEnabled_;
    return enabled ? Color::label() : detail::disabledColor();
}

void SegmentView::setSelected(bool selected) {
    if (selected_ == selected) {
        return;
    }
    selected_ = selected;
    setNeedsBackgroundAndContentViewUpdate();
    updateMasking();
}

void SegmentView::setHighlighted(bool highlighted) {
    if (highlighted_ == highlighted) {
        return;
    }
    highlighted_ = highlighted;
    setNeedsBackgroundAndContentViewUpdate();
}

void SegmentView::setSelectionIndicatorDragged(bool dragged) {
    if (selectionIndicatorDragged_ == dragged) {
        return;
    }
    selectionIndicatorDragged_ = dragged;
    setNeedsBackgroundAndContentViewUpdate();
}

void SegmentView::setHovered(bool hovered) {
    if (hovered_ == hovered) {
        return;
    }
    hovered_ = hovered;
    if (info_) {
        View::performWithoutAnimation([this] { updateSelectionIndicator(); });
    }
}

void SegmentView::setAnimatingSelectionIndicator(bool animating) {
    if (animatingSelectionIndicator_ == animating) {
        return;
    }
    animatingSelectionIndicator_ = animating;
    setNeedsBackgroundAndContentViewUpdate();
    if (info_) {
        View::performWithoutAnimation([this] { updateSelectionIndicator(); });
    }
}

void SegmentView::setMomentary(bool momentary) {
    if (momentary_ == momentary) {
        return;
    }
    momentary_ = momentary;
    updateTextColors();
}

void SegmentView::setControlEnabled(bool enabled) {
    if (controlEnabled_ == enabled) {
        return;
    }
    controlEnabled_ = enabled;
    setNeedsBackgroundAndContentViewUpdate();
}

void SegmentView::setNeedsBackgroundAndContentViewUpdate() {
    needsBackgroundAndContentViewUpdate_ = true;
    setNeedsLayout();
}

void SegmentView::updateBackgroundAndContentViewsIfNeeded() {
    if (needsBackgroundAndContentViewUpdate_) {
        updateBackgroundAndContentViews();
    }
}

void SegmentView::forceInfoDisplay() {
    updateBackgroundAndContentViews();
    if (info_) {
        info_->layoutIfNeeded();
    }
}

void SegmentView::updateBackgroundAndContentViews() {
    if (!info_) {
        return;
    }
    updateTextColors();
    updateHighlight();
    updateSelectionIndicator();
    positionInfo();
    needsBackgroundAndContentViewUpdate_ = false;
}

void SegmentView::updateTextColors() {
    if (title_) {
        // The selected font while the lens is dragged over the segment, and otherwise while it is
        // selected.
        const bool medium = selectionIndicatorDragged_ ? highlighted_ : selected_;
        if (medium != mediumFont_ || contentSize_ == ipr::Size{}) {
            mediumFont_ = medium;
            title_->setFont(titleFont(medium));
            contentSize_ = title_->intrinsicContentSize();
        }
        title_->setTextColor(foregroundColor());
    }
    updateMasking();
}

void SegmentView::updateMasking() {
    if (title_) {
        return;
    }
    const auto image = segment_.image;
    if (!image) {
        contentSize_ = {};
        info_->layer()->setContent(nullptr);
        return;
    }
    const auto &traits = traitCollection();
    auto displayed = image;
    if (image->renderingMode() != ImageRenderingMode::AlwaysOriginal) {
        displayed = image->withTintColor(foregroundColor().resolvedColor(traits));
    }
    displayed = displayed->withTraitCollection(traits);
    contentSize_ = displayed->size();
    // A UIImageView animates its contents only when asked to (_animatesContents); the segment's
    // image changes at once.
    info_->layer()->setContent(displayed->makeContent());
}

void SegmentView::updateHighlight() {
    // Only a highlighted segment that is neither selected nor under the dragged lens dims its info view:
    // to.2 in the light appearance and.4 in the dark one. Inside the selection animation the fade takes
    // that animation's.2 seconds, as a nested animation inherits the enclosing duration.
    const bool dims = highlighted_ && !selected_ && !selectionIndicatorDragged_;
    const double alpha = dims ? (isDark(traitCollection()) ? 0.4 : 0.2) : 1;
    // An unchanged model value adds no animation and leaves a running fade alone.
    const auto target = ViewAnimationState::targetValue(*info_, AnimatableProperty::Alpha);
    if ((target ? std::get<double>(*target) : info_->alpha()) == alpha) {
        return;
    }
    const auto change = [this, alpha] { info_->setAlpha(alpha); };
    // UiUi animations advance with the window's display updates; outside a window the value is set.
    if (ViewAnimationState::areAnimationsEnabled() && window()) {
        // Animate over 0.47s using the default curve, beginning from the current state.
        View::animate(
            highlightDuration,
            0,
            AnimationOptions(AnimationCurve::Default, 1, false, false, false, true),
            change
        );
    } else {
        change();
    }
}

void SegmentView::updateSelectionIndicator() {
    const bool shows = selectionIndicatorDragged_ ? highlighted_ : selected_;
    if (!shows) {
        updateSelectionToTransform(true);
        return;
    }
    // Momentary segments, hovered segments whose selection indicator is at rest, and reduced motion
    // use a per-segment indicator; sliding controls otherwise remove it. The info transform stays the
    // identity: a dragged, highlighted segment takes the style's segmentSelectionScaleFactor, which
    // the glass style sets to 1 (the default provider's 0.95 does not apply to the lens control).
    if (!momentary_ && !(hovered_ && !animatingSelectionIndicator_)) {
        if (selectionIndicatorView_) {
            selectionIndicatorView_->removeFromSuperview();
            selectionIndicatorView_.reset();
        }
        return;
    }
    if (!selectionIndicatorView_) {
        insertSelectionView();
    }
    updateSelectionToTransform(false);
}

void SegmentView::insertSelectionView() {
    // A resting Large lens with the control foreground fill, below the info view, starting at the
    // hidden transform and zero opacity without animation.
    selectionIndicatorView_ = std::make_shared<LiquidLensView>(LiquidLensStyle::Large);
    selectionIndicatorView_->layer()->setName("SegmentSelectionIndicator");
    selectionIndicatorView_->setRestingBackgroundColor(detail::controlForegroundColor());
    insertSubview(selectionIndicatorView_, 0);
    selectionScale_ = {hiddenSelectionScale, hiddenSelectionScale, hiddenSelectionScale};
    selectionOpacity_ = {0, 0, 0};
    updateSelectionIndicatorGeometry();
}

void SegmentView::updateSelectionToTransform(bool hideSelection) {
    if (hideSelection) {
        // The info transform does not change, so hiding removes the indicator immediately.
        if (selectionIndicatorView_) {
            selectionIndicatorView_->removeFromSuperview();
            selectionIndicatorView_.reset();
        }
        return;
    }
    // The transform and opacity change inside the caller's animation, the selection animation's
    // .2 seconds, and at once outside one.
    const auto window = this->window();
    const double duration = window ? ViewAnimationState::currentAnimationDuration() : 0;
    const auto scene = window ? window->windowScene() : nullptr;
    const auto now = scene ? scene->currentMediaTime() : std::nullopt;
    selectionScale_.setTarget(1, duration, now);
    selectionOpacity_.setTarget(1, duration, now);
    updateSelectionIndicatorGeometry();
    if (selectionScale_.duration > 0 || selectionOpacity_.duration > 0) {
        setNeedsAnimationUpdate();
    }
}

void SegmentView::positionInfo() {
    if (!info_) {
        return;
    }
    // The fitting size, at most the content rectangle (the bounds), centered in it; the origin is
    // rounded to the display scale and the width rounded up to it (UIRoundToViewScale,
    // UICeilToViewScale), and a height of at most one point is zero.
    const auto size = bounds().size;
    const double scale = std::max(1.0, traitCollection().displayScale);
    const double width = std::min(contentSize_.width, std::max(0.0, size.width));
    const double height = std::min(contentSize_.height, std::max(0.0, size.height));
    const ipr::Rect frame{
        std::round((size.width - width) * 0.5 * scale) / scale,
        std::round((size.height - height) * 0.5 * scale) / scale,
        std::ceil(width * scale) / scale,
        height > 1 ? height : 0
    };
    const ipr::Point center{frame.origin.x + frame.size.width / 2, frame.origin.y + frame.size.height / 2};
    // Setting the frame it already has changes nothing, and leaves a running frame animation alone.
    const auto targetBounds = ViewAnimationState::targetBounds(*info_);
    const auto targetCenter = ViewAnimationState::targetValue(*info_, AnimatableProperty::Center);
    const auto modelSize = targetBounds ? targetBounds->size : info_->bounds().size;
    const auto modelCenter = targetCenter ? std::get<ipr::Point>(*targetCenter) : info_->center();
    if (modelSize == frame.size && modelCenter == center) {
        return;
    }
    info_->setFrame(frame);
}

void SegmentView::updateSelectionIndicatorGeometry() {
    if (!selectionIndicatorView_) {
        return;
    }
    const auto size = bounds().size;
    selectionIndicatorView_->setFrame({0, 0, size.width, size.height});
    // The segment inset by two points; the transform scales it about its center.
    const double scale = selectionScale_.value;
    const ipr::Size resting{std::max(0.0, size.width - 4) * scale, std::max(0.0, size.height - 4) * scale};
    selectionIndicatorView_->setLensGeometry({size.width / 2, size.height / 2}, resting, resting);
    // selectionOpacity_ carries the enclosing block's timing itself; the value it shows each frame is
    // committed as it is, never captured by that block (a captured animation would keep running under
    // the later direct writes, as UIKit's does).
    const double opacity = std::clamp(selectionOpacity_.value, 0.0, 1.0);
    View::performWithoutAnimation([this, opacity] { selectionIndicatorView_->setAlpha(opacity); });
}

void SegmentView::traitCollectionDidChange(const TraitCollection &previous) {
    View::traitCollectionDidChange(previous);
    if (previous.hasDifferentColorAppearance(traitCollection())) {
        View::performWithoutAnimation([this] { updateBackgroundAndContentViews(); });
    }
}

void SegmentView::layoutSubviews() {
    if (!info_) {
        return;
    }
    if (!needsBackgroundAndContentViewUpdate_) {
        positionInfo();
    }
    updateBackgroundAndContentViewsIfNeeded();
    updateSelectionIndicatorGeometry();
}

bool SegmentView::advanceAnimations(double timestamp) {
    if (!info_) {
        return false;
    }
    bool pending = selectionScale_.advance(timestamp);
    pending = selectionOpacity_.advance(timestamp) || pending;
    updateSelectionIndicatorGeometry();
    return pending;
}
} // namespace uiui::detail::segmentedControl
