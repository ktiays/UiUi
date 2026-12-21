//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/ActivityIndicatorView/ActivityIndicatorView.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>

namespace uiui {

namespace {

constexpr std::array<double, ActivityIndicatorView::kStepCount> kStepAlphaTable = {
    1.000,
    0.915,
    0.830,
    0.745,
    0.660,
    0.575,
    0.490,
    0.405,
    0.320,
    0.320,
    0.320,
    0.320,
    0.320,
    0.320,
    0.320,
    0.320,
};

// Draws each spoke with kCGBlendModeCopy and alpha 0.85, multiplying the resolved color's alpha by 0.85.
constexpr double kSpokeBlendAlpha = 0.85;

// Clockwise spoke unit vectors starting at 9 o'clock.
constexpr double kInvSqrt2 = std::numbers::sqrt2 * 0.5;

struct SpokeDirection {
    double cosAngle;
    double sinAngle;
};

constexpr std::array<SpokeDirection, ActivityIndicatorView::kSpokeCount> kClockwiseDirections = {{
    {-1.0, 0.0},
    {-kInvSqrt2, -kInvSqrt2},
    {0.0, -1.0},
    {kInvSqrt2, -kInvSqrt2},
    {1.0, 0.0},
    {kInvSqrt2, kInvSqrt2},
    {0.0, 1.0},
    {-kInvSqrt2, kInvSqrt2},
}};

ActivityIndicatorViewStyle normalizeStyle(ActivityIndicatorViewStyle style) {
    return style == ActivityIndicatorViewStyle::Large ? ActivityIndicatorViewStyle::Large
                                                      : ActivityIndicatorViewStyle::Medium;
}

} // namespace

ActivityIndicatorView::ActivityIndicatorView(ActivityIndicatorViewStyle style)
    : gearLayer_(std::make_shared<ipr::Layer>()), activityIndicatorViewStyle_(normalizeStyle(style)) {
    layer()->setName("ActivityIndicatorView");
    setHidden(true);

    gearLayer_->setName("Gear");
    layer()->addSublayer(gearLayer_);

    for (size_t cw = 0; cw < kSpokeCount; ++cw) {
        auto spoke = std::make_shared<ipr::Layer>();
        spoke->setName("Spoke" + std::to_string(cw));
        spoke->setAnchorPoint({0.5, 0.5});
        spoke->setCornerCurve(ipr::CornerCurve::Circular);
        spoke->setAllowsEdgeAntialiasing(true);
        gearLayer_->addSublayer(spoke);
        spokeLayers_[cw] = std::move(spoke);
    }

    const ipr::Size initial = defaultSizeForStyle(activityIndicatorViewStyle_);
    layer()->setBounds({0.0, 0.0, initial.width, initial.height});
    layer()->setPosition({initial.width * 0.5, initial.height * 0.5});

    updateSubviewFramesWithBounds(bounds());
    updateGearGeometry();
    applyStep(currentStep_);
}

ActivityIndicatorView::~ActivityIndicatorView() = default;

ipr::Size ActivityIndicatorView::defaultSizeForStyle(ActivityIndicatorViewStyle style) {
    if (style == ActivityIndicatorViewStyle::Large) {
        return {37.0, 37.0};
    }
    return {20.0, 20.0};
}

Color ActivityIndicatorView::defaultColorForStyle(ActivityIndicatorViewStyle) {
    return Color::secondaryLabel();
}

double ActivityIndicatorView::alphaValueForStep(int step) {
    const int normalized = ((step % kStepCount) + kStepCount) % kStepCount;
    return kStepAlphaTable[static_cast<size_t>(normalized)];
}

double ActivityIndicatorView::widthForGearWidth(double gearWidth) {
    return gearWidth == 37.0 ? 35.0 : gearWidth;
}

double ActivityIndicatorView::spokeWidthForGearWidth(double gearWidth) const {
    if (gearWidth == 20.0) {
        return 1.25;
    }
    if (gearWidth == 37.0) {
        return 2.5;
    }
    const double scale = traitCollection().displayScale > 0.0 ? traitCollection().displayScale : 1.0;
    return std::max(1.0, std::round((gearWidth / 15.5) * scale) / scale);
}

double ActivityIndicatorView::spokeLengthForGearWidth(double gearWidth) const {
    if (gearWidth == 37.0) {
        return 12.0;
    }
    const double scale = traitCollection().displayScale > 0.0 ? traitCollection().displayScale : 1.0;
    if (gearWidth == 20.0) {
        return std::round(6.5 * scale) / scale;
    }
    return std::max(1.0, std::floor((gearWidth * 0.5 / 1.5) * scale) / scale);
}

ActivityIndicatorViewStyle ActivityIndicatorView::activityIndicatorViewStyle() const {
    return activityIndicatorViewStyle_;
}

void ActivityIndicatorView::setActivityIndicatorViewStyle(ActivityIndicatorViewStyle style) {
    if (style != ActivityIndicatorViewStyle::Medium && style != ActivityIndicatorViewStyle::Large) {
        return;
    }
    if (activityIndicatorViewStyle_ == style) {
        return;
    }
    activityIndicatorViewStyle_ = style;
    updateSubviewFramesWithBounds(bounds());
    updateGearGeometry();
    applyStep(currentStep_);
    setNeedsLayout();
}

bool ActivityIndicatorView::hidesWhenStopped() const {
    return hidesWhenStopped_;
}

void ActivityIndicatorView::setHidesWhenStopped(bool hidesWhenStopped) {
    hidesWhenStopped_ = hidesWhenStopped;
    if (!isAnimating_) {
        setHidden(hidesWhenStopped_);
    }
}

Color ActivityIndicatorView::color() const {
    return color_.value_or(defaultColorForStyle(activityIndicatorViewStyle_));
}

void ActivityIndicatorView::setColor(std::optional<Color> color) {
    if (color_ == color) {
        return;
    }
    color_ = std::move(color);
    applyStep(currentStep_);
    setNeedsLayout();
}

bool ActivityIndicatorView::isAnimating() const {
    return isAnimating_;
}

void ActivityIndicatorView::startAnimating() {
    if (isAnimating_) {
        return;
    }
    isAnimating_ = true;
    if (hidesWhenStopped_) {
        setHidden(false);
    }
    setUpAnimation();
}

void ActivityIndicatorView::stopAnimating() {
    if (!isAnimating_) {
        return;
    }
    tearDownAnimation();
    isAnimating_ = false;
    if (hidesWhenStopped_) {
        setHidden(true);
    }
}

ipr::Size ActivityIndicatorView::sizeThatFits(ipr::Size) const {
    return defaultSizeForStyle(activityIndicatorViewStyle_);
}

void ActivityIndicatorView::setBounds(ipr::Rect bounds) {
    View::setBounds(bounds);
    updateSubviewFramesWithBounds(this->bounds());
}

void ActivityIndicatorView::setFrame(ipr::Rect frame) {
    View::setFrame(frame);
    updateSubviewFramesWithBounds(bounds());
}

void ActivityIndicatorView::layoutSubviews() {
    View::layoutSubviews();
    updateSubviewFramesWithBounds(bounds());
    updateGearGeometry();
    applyStep(currentStep_);
}

void ActivityIndicatorView::traitCollectionDidChange(const TraitCollection &previous) {
    View::traitCollectionDidChange(previous);
    if (previous.displayScale != traitCollection().displayScale) {
        updateGearGeometry();
        setNeedsLayout();
    }
    if (previous.hasDifferentColorAppearance(traitCollection())) {
        applyStep(currentStep_);
        setNeedsLayout();
    }
}

// Pauses ticks while detached and resumes automatically once attached to a window.
void ActivityIndicatorView::didMoveToWindow() {
    View::didMoveToWindow();
    startTimestamp_.reset();
    if (isAnimating_ && window()) {
        setNeedsAnimationUpdate();
    }
}

bool ActivityIndicatorView::advanceAnimations(double timestamp) {
    if (!isAnimating_ || !window()) {
        startTimestamp_.reset();
        return false;
    }
    if (!std::isfinite(timestamp)) {
        return true;
    }
    if (!startTimestamp_) {
        startTimestamp_ = timestamp;
        baseStep_ = (currentStep_ + 1) % kStepCount;
        currentStep_ = baseStep_;
        applyStep(currentStep_);
        return true;
    }
    const double elapsed = std::max(0.0, timestamp - *startTimestamp_);
    const double rawSteps = (elapsed / kFullLoopDuration) * static_cast<double>(kStepCount);
    const int stepOffset = static_cast<int>(std::floor(rawSteps + 1e-9)) % kStepCount;
    const int step = (baseStep_ + stepOffset) % kStepCount;
    if (step != currentStep_) {
        currentStep_ = step;
        applyStep(currentStep_);
    }
    return true;
}

ipr::Rect ActivityIndicatorView::animatingImageViewFrameForBounds(ipr::Rect bounds) const {
    const ipr::Size gearBoxSize = defaultSizeForStyle(activityIndicatorViewStyle_);
    return {
        std::floor((bounds.size.width - gearBoxSize.width) * 0.5),
        std::floor((bounds.size.height - gearBoxSize.height) * 0.5),
        gearBoxSize.width,
        gearBoxSize.height,
    };
}

void ActivityIndicatorView::updateSubviewFramesWithBounds(ipr::Rect bounds) {
    gearLayer_->setFrame(animatingImageViewFrameForBounds(bounds));
}

void ActivityIndicatorView::setUpAnimation() {
    startTimestamp_.reset();
    if (window()) {
        setNeedsAnimationUpdate();
    }
}

// Preserves currentStep_ on the spoke layers so an indicator with hidesWhenStopped == false remains frozen
// at its last step.
void ActivityIndicatorView::tearDownAnimation() {
    startTimestamp_.reset();
}

// Configures the 8 spoke capsules around the active gear center (10.0, 10.0 for Medium; 17.5, 17.5 for
// Large).
void ActivityIndicatorView::updateGearGeometry() {
    const ipr::Size boxSize = defaultSizeForStyle(activityIndicatorViewStyle_);
    const double activeGearWidth = widthForGearWidth(boxSize.width);
    const double outerRadius = activeGearWidth * 0.5;
    const double spokeHalfWidth = spokeWidthForGearWidth(boxSize.width);
    const double spokeThickness = 2.0 * spokeHalfWidth;
    const double spokeLength = spokeLengthForGearWidth(boxSize.width);
    const double radialCenter = outerRadius - spokeLength * 0.5;

    for (size_t cw = 0; cw < kSpokeCount; ++cw) {
        const auto &spoke = spokeLayers_[cw];
        const auto [cosAngle, sinAngle] = kClockwiseDirections[cw];
        spoke->setBounds({0.0, 0.0, spokeLength, spokeThickness});
        spoke->setCornerRadius(spokeHalfWidth);
        spoke->setPosition({outerRadius + radialCenter * cosAngle, outerRadius + radialCenter * sinAngle});

        ipr::Transform3D rotation;
        rotation.m11 = cosAngle;
        rotation.m12 = sinAngle;
        rotation.m21 = sinAngle == 0.0 ? 0.0 : -sinAngle;
        rotation.m22 = cosAngle;
        spoke->setTransform(rotation);
    }
}

void ActivityIndicatorView::applyStep(int step) {
    const ipr::Color resolved = color().components(traitCollection());
    const double baseOpacity = static_cast<double>(resolved.alpha) * kSpokeBlendAlpha;
    for (size_t cw = 0; cw < kSpokeCount; ++cw) {
        const int spokeStep = (step + kStepCount - 2 * static_cast<int>(cw)) % kStepCount;
        spokeLayers_[cw]->setBackgroundColor({resolved.red, resolved.green, resolved.blue, 1.0f});
        spokeLayers_[cw]->setOpacity(baseOpacity * alphaValueForStep(spokeStep));
    }
}

} // namespace uiui
