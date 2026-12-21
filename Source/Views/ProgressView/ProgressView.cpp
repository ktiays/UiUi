//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/ProgressView/ProgressView.h"
#include "Source/Animation/ViewAnimation/Internal/ViewAnimationState.h"
#include "Source/Views/ImageView/Internal/ImageContentLayout.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include <algorithm>
#include <cmath>

namespace uiui {

namespace {

float clampProgressValue(float value) {
    if (!std::isfinite(value)) {
        return value > 0.0f ? 1.0f : 0.0f;
    }
    return std::clamp(value, 0.0f, 1.0f);
}

bool isValidStyle(ProgressViewStyle style) {
    return static_cast<unsigned>(style) < 2u;
}

} // namespace

ProgressView::ProgressView(ProgressViewStyle style)
    : trackLayer_(std::make_shared<ipr::Layer>()), progressLayer_(std::make_shared<ipr::Layer>()),
      progressViewStyle_(isValidStyle(style) ? style : ProgressViewStyle::Default) {
    layer()->setName("ProgressView");
    setClipsToBounds(false);

    trackLayer_->setName("Track");
    progressLayer_->setName("Progress");
    layer()->addSublayer(trackLayer_);
    layer()->addSublayer(progressLayer_);

    const ipr::Size initial = sizeThatFits(defaultSize());
    layer()->setBounds({0.0, 0.0, initial.width, initial.height});
    layer()->setPosition({initial.width * 0.5, initial.height * 0.5});

    updateImages();
    layoutProgressLayers();
}

ProgressView::~ProgressView() = default;

ipr::Size ProgressView::defaultSize() {
    return {160.0, 11.0};
}

ProgressViewStyle ProgressView::progressViewStyle() const {
    return progressViewStyle_;
}

void ProgressView::setProgressViewStyle(ProgressViewStyle style) {
    if (!isValidStyle(style) || progressViewStyle_ == style) {
        return;
    }
    progressViewStyle_ = style;
    resizeHeightToFit();
    updateImages();
    layoutProgressLayers();
    setNeedsLayout();
}

float ProgressView::progress() const {
    return progress_;
}

void ProgressView::setProgress(float progress) {
    const float clamped = clampProgressValue(progress);
    if (progress_ == clamped && !progressAnimation_) {
        return;
    }
    progressAnimation_.reset();
    isAnimating_ = false;
    progress_ = clamped;
    displayedProgress_ = static_cast<double>(clamped);
    displayedAlpha_ = (clamped == 0.0f) ? 0.0 : 1.0;
    layoutProgressLayers();
    setNeedsLayout();
}

void ProgressView::setProgress(float progress, bool animated) {
    if (!animated || !detail::ViewAnimationState::areAnimationsEnabled()) {
        setProgress(progress);
        return;
    }
    const float clamped = clampProgressValue(progress);
    const double duration = std::abs(displayedProgress_ - static_cast<double>(clamped));
    setProgressAnimated(clamped, duration);
}

void ProgressView::setProgressAnimated(float clamped, double duration) {
    if (progress_ == clamped) {
        return;
    }
    progress_ = clamped;

    // Zero-crossing duration floor: fading the fill bar down to 0.0 or up from 0.0 enforces at least 0.2 s
    // so tiny increments near zero do not pop opacity instantaneously.
    if (clamped == 0.0f || displayedAlpha_ == 0.0) {
        duration = std::max(duration, 0.2);
    }

    if (!(duration > 0.0)) {
        progressAnimation_.reset();
        isAnimating_ = false;
        displayedProgress_ = static_cast<double>(clamped);
        displayedAlpha_ = (clamped == 0.0f) ? 0.0 : 1.0;
        layoutProgressLayers();
        setNeedsLayout();
        return;
    }

    ProgressAnimation animation;
    animation.fromProgress = displayedProgress_;
    animation.toProgress = static_cast<double>(clamped);
    animation.fromAlpha = displayedAlpha_;
    animation.toAlpha = (clamped == 0.0f) ? 0.0 : 1.0;
    animation.duration = duration;
    if (const auto currentWindow = window()) {
        if (const auto scene = currentWindow->windowScene()) {
            animation.startTimestamp = scene->currentMediaTime();
        }
    }
    progressAnimation_ = animation;
    isAnimating_ = true;
    setNeedsLayout();
    setNeedsAnimationUpdate();
}

const std::optional<Color> &ProgressView::progressTintColor() const {
    return progressTintColor_;
}

void ProgressView::setProgressTintColor(std::optional<Color> color) {
    if (progressTintColor_ == color) {
        return;
    }
    progressTintColor_ = std::move(color);
    progressImage_.reset();
    updateImages();
    if (!isAnimating_) {
        setNeedsLayout();
    }
}

const std::optional<Color> &ProgressView::trackTintColor() const {
    return trackTintColor_;
}

void ProgressView::setTrackTintColor(std::optional<Color> color) {
    if (trackTintColor_ == color) {
        return;
    }
    trackTintColor_ = std::move(color);
    trackImage_.reset();
    updateImages();
    setNeedsLayout();
}

const std::shared_ptr<const Image> &ProgressView::progressImage() const {
    return progressImage_;
}

void ProgressView::setProgressImage(std::shared_ptr<const Image> image) {
    if (progressImage_ == image) {
        return;
    }
    progressImage_ = std::move(image);
    progressTintColor_.reset();
    updateImages();
    layoutProgressLayers();
    if (!isAnimating_) {
        setNeedsLayout();
    }
}

const std::shared_ptr<const Image> &ProgressView::trackImage() const {
    return trackImage_;
}

void ProgressView::setTrackImage(std::shared_ptr<const Image> image) {
    if (trackImage_ == image) {
        return;
    }
    trackImage_ = std::move(image);
    trackTintColor_.reset();
    updateImages();
    layoutProgressLayers();
    setNeedsLayout();
}

EdgeInsets ProgressView::alignmentRectInsets() const {
    if (!trackImage_ && !progressImage_) {
        if (progressViewStyle_ == ProgressViewStyle::Bar) {
            return {0.0, 0.0, 1.0, 0.0};
        }
        return {};
    }
    return {};
}

ipr::Size ProgressView::sizeThatFits(ipr::Size availableSize) const {
    double height = 4.0;
    if (progressViewStyle_ == ProgressViewStyle::Bar) {
        const double scale = traitCollection().displayScale > 0.0 ? traitCollection().displayScale : 1.0;
        height = std::ceil(2.5 * scale) / scale;
    }
    return {availableSize.width, height};
}

void ProgressView::setBounds(ipr::Rect bounds) {
    bounds.size = sizeThatFits(bounds.size);
    const ipr::Size previousSize = this->bounds().size;
    View::setBounds(bounds);
    updateImages();
    layoutProgressLayers();
    if (bounds.size != previousSize) {
        setNeedsLayout();
        if (detail::ViewAnimationState::isCapturing()) {
            layoutIfNeeded();
        }
    }
}

void ProgressView::setFrame(ipr::Rect frame) {
    frame.size = sizeThatFits(frame.size);
    const ipr::Size previousSize = bounds().size;
    View::setFrame(frame);
    updateImages();
    layoutProgressLayers();
    if (frame.size != previousSize) {
        setNeedsLayout();
        if (detail::ViewAnimationState::isCapturing()) {
            layoutIfNeeded();
        }
    }
}

void ProgressView::setSemanticContentAttribute(SemanticContentAttribute attribute) {
    View::setSemanticContentAttribute(attribute);
    updateImages();
    layoutProgressLayers();
}

void ProgressView::layoutSubviews() {
    View::layoutSubviews();
    updateImages();
    layoutProgressLayers();
}

void ProgressView::traitCollectionDidChange(const TraitCollection &previous) {
    View::traitCollectionDidChange(previous);
    if (previous.displayScale != traitCollection().displayScale &&
        progressViewStyle_ == ProgressViewStyle::Bar) {
        resizeHeightToFit();
    }
    if (previous.hasDifferentColorAppearance(traitCollection()) ||
        previous.displayScale != traitCollection().displayScale ||
        previous.layoutDirection != traitCollection().layoutDirection) {
        updateImages();
        layoutProgressLayers();
        setNeedsLayout();
    }
}

void ProgressView::tintColorDidChange() {
    View::tintColorDidChange();
    if (!progressImage_ && !progressTintColor_) {
        updateImages();
    }
}

bool ProgressView::advanceAnimations(double timestamp) {
    if (!progressAnimation_) {
        isAnimating_ = false;
        return false;
    }
    if (!std::isfinite(timestamp)) {
        return true;
    }
    auto &animation = *progressAnimation_;
    if (!animation.startTimestamp) {
        animation.startTimestamp = timestamp;
    }
    const double elapsed = std::max(0.0, timestamp - *animation.startTimestamp);
    const double fraction = (animation.duration > 0.0 && elapsed + 1e-6 < animation.duration)
                                ? std::clamp(elapsed / animation.duration, 0.0, 1.0)
                                : 1.0;
    displayedProgress_ = std::lerp(animation.fromProgress, animation.toProgress, fraction);
    displayedAlpha_ = std::lerp(animation.fromAlpha, animation.toAlpha, fraction);
    const bool running = fraction < 1.0;
    if (!running) {
        displayedProgress_ = animation.toProgress;
        displayedAlpha_ = animation.toAlpha;
        progressAnimation_.reset();
        isAnimating_ = false;
    }
    layoutProgressLayers();
    return running;
}

Color ProgressView::defaultTrackColorForCurrentStyle() const {
    if (progressViewStyle_ == ProgressViewStyle::Bar) {
        return Color::clear();
    }
    return Color::systemFill();
}

// Configures rounded capsule or sharp rectangular layers directly without rasterizing stretchable bitmaps
// unless custom trackImage / progressImage artwork is provided.
void ProgressView::updateImages() {
    const double barHeight = bounds().size.height > 0.0 ? bounds().size.height : defaultSize().height;
    const double cornerRadius = progressViewStyle_ == ProgressViewStyle::Default ? barHeight * 0.5 : 0.0;

    if (!trackImage_) {
        trackLayer_->setContent(nullptr);
        trackLayer_->setContentTransform({});
        trackLayer_->setAllowsEdgeAntialiasing(false);
        trackLayer_->setCornerCurve(ipr::CornerCurve::Circular);
        trackLayer_->setCornerRadius(cornerRadius);
        const Color trackColor = trackTintColor_.value_or(defaultTrackColorForCurrentStyle());
        trackLayer_->setBackgroundColor(trackColor.components(traitCollection()));
    } else {
        trackLayer_->setBackgroundColor({0.0f, 0.0f, 0.0f, 0.0f});
        trackLayer_->setCornerRadius(0.0);
    }

    if (!progressImage_) {
        progressLayer_->setContent(nullptr);
        progressLayer_->setContentTransform({});
        progressLayer_->setAllowsEdgeAntialiasing(false);
        progressLayer_->setCornerCurve(ipr::CornerCurve::Circular);
        progressLayer_->setCornerRadius(cornerRadius);
        const Color fillColor = progressTintColor_.value_or(tintColor());
        progressLayer_->setBackgroundColor(fillColor.components(traitCollection()));
    } else {
        progressLayer_->setBackgroundColor({0.0f, 0.0f, 0.0f, 0.0f});
        progressLayer_->setCornerRadius(0.0);
    }
}

void ProgressView::applyCustomImage(
    const std::shared_ptr<ipr::Layer> &targetLayer, const std::shared_ptr<const Image> &image, ipr::Size size
) const {
    if (!image || !(size.height > 0.0)) {
        targetLayer->setContent(nullptr);
        targetLayer->setContentTransform({});
        targetLayer->setAllowsEdgeAntialiasing(false);
        return;
    }
    auto resolved = image->rendersAsTemplate()
                        ? image->withTintColor(tintColor().resolvedColor(traitCollection()))
                        : image;
    if (resolved) {
        resolved = resolved->withTraitCollection(traitCollection());
    }
    // Bar style wraps images for right-to-left layout direction.
    if (resolved && progressViewStyle_ == ProgressViewStyle::Bar && shouldReverseLayoutDirection()) {
        resolved = resolved->withHorizontallyFlippedOrientation();
    }
    const double layoutWidth =
        size.width > 0.0 ? size.width : std::max(resolved ? resolved->size().width : 0.0, 1.0);
    const auto layout = detail::ImageContentLayout::layoutForSource(
        resolved, ipr::ContentGravity::Resize, traitCollection().displayScale, {layoutWidth, size.height}
    );
    if (layout.hasContents()) {
        targetLayer->setContent(layout.contents());
        targetLayer->setContentTransform(layout.contentsTransform());
        targetLayer->setAllowsEdgeAntialiasing(resolved && resolved->isSymbolImage());
    } else {
        targetLayer->setContent(nullptr);
        targetLayer->setContentTransform({});
        targetLayer->setAllowsEdgeAntialiasing(false);
    }
}

void ProgressView::layoutProgressLayers() {
    const ipr::Size size = bounds().size;
    const double barWidth = size.width;
    const double barHeight = size.height;

    trackLayer_->setFrame({0.0, 0.0, barWidth, barHeight});

    const EdgeInsets insets = alignmentRectInsets();
    const double alignWidth = barWidth - insets.left - insets.right;
    const double rawWidth = std::round(alignWidth * displayedProgress_);
    const bool isRTL = shouldReverseLayoutDirection();
    double x = isRTL ? (alignWidth - rawWidth) : 0.0;

    const double opacity = progressAnimation_ ? displayedAlpha_ : (displayedProgress_ == 0.0 ? 0.0 : 1.0);
    progressLayer_->setOpacity(opacity);

    const double minWidth = progressImage_ ? 0.0 : 2.0 * barHeight;
    double fillWidth = rawWidth;
    if (rawWidth < minWidth) {
        if (isRTL) {
            x -= (minWidth - rawWidth);
        }
        fillWidth = minWidth;
    }

    progressLayer_->setFrame({x, 0.0, fillWidth, barHeight});

    if (trackImage_) {
        applyCustomImage(trackLayer_, trackImage_, {barWidth, barHeight});
    }
    if (progressImage_) {
        applyCustomImage(progressLayer_, progressImage_, {fillWidth, barHeight});
    }
}

void ProgressView::resizeHeightToFit() {
    const ipr::Rect currentBounds = bounds();
    const ipr::Size fitted = sizeThatFits(currentBounds.size);
    if (fitted == currentBounds.size) {
        return;
    }
    const auto outer = outermostLayer();
    const ipr::Point anchor = outer->anchorPoint();
    const ipr::Point pos = center();
    if (transform() == ipr::Transform3D{}) {
        const ipr::Rect nextFrame{
            pos.x - currentBounds.size.width * anchor.x,
            pos.y - currentBounds.size.height * anchor.y,
            fitted.width,
            fitted.height,
        };
        if (weak_from_this().lock()) {
            View::setFrame(nextFrame);
        } else {
            outer->setBounds({currentBounds.origin.x, currentBounds.origin.y, fitted.width, fitted.height});
            outer->setPosition(
                {nextFrame.origin.x + fitted.width * anchor.x, nextFrame.origin.y + fitted.height * anchor.y}
            );
        }
    } else {
        const ipr::Rect nextBounds{
            currentBounds.origin.x, currentBounds.origin.y, fitted.width, fitted.height
        };
        if (weak_from_this().lock()) {
            View::setBounds(nextBounds);
        } else {
            layer()->setBounds(nextBounds);
        }
    }
}

} // namespace uiui
