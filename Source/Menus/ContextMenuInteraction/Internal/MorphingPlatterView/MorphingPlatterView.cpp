//
//  Created by ktiays on 2026/12/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Menus/ContextMenuInteraction/Internal/MorphingPlatterView/MorphingPlatterView.h"
#include "Scene/PortalLayer.h"
#include "UiUi/Animation/Spring.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Views/View/MultiLayer.h"
#include <algorithm>
#include <cmath>

namespace uiui::detail::contextMenu {
namespace {

constexpr double highlightGrowthPoints = 8.0;
constexpr double highlightMinimumScale = 0.9;
constexpr double secondaryHighlightShadowOpacity = 0.18;

// Matches UIKit's _UIGravityWellEffect highlight spring (dampingRatio 0.6, response 0.4).
const Spring highlightSpring = Spring::fromResponse(0.4, 0.6);

ipr::Transform3D scaleTransform(double scale) {
    ipr::Transform3D transform;
    transform.m11 = scale;
    transform.m22 = scale;
    return transform;
}

bool advanceSpringChannel(
    double &value, double &velocity, double target, double delta, double tolerance = 0.001
) {
    if (delta > 0) {
        highlightSpring.update(value, velocity, target, delta);
    }
    if (std::abs(value - target) < tolerance && std::abs(velocity) < tolerance * 10) {
        value = target;
        velocity = 0;
        return false;
    }
    return true;
}

ipr::CornerRadii lerpRadii(const ipr::CornerRadii &a, const ipr::CornerRadii &b, double t) {
    return {
        std::lerp(a.topLeft, b.topLeft, t),
        std::lerp(a.bottomLeft, b.bottomLeft, t),
        std::lerp(a.bottomRight, b.bottomRight, t),
        std::lerp(a.topRight, b.topRight, t)
    };
}

bool hasPositiveRadius(const ipr::CornerRadii &radii) {
    return radii.topLeft > 0 || radii.bottomLeft > 0 || radii.bottomRight > 0 || radii.topRight > 0;
}

} // namespace

std::shared_ptr<MorphingPlatterView> MorphingPlatterView::createForHighlight(
    const std::shared_ptr<View> &sourceView, const std::shared_ptr<Window> &window
) {
    if (!sourceView || !window || sourceView->window() != window) {
        return nullptr;
    }
    std::shared_ptr<MorphingPlatterView> platter(new MorphingPlatterView());
    platter->buildAndAttach(sourceView, window, false);
    return platter;
}

std::shared_ptr<MorphingPlatterView>
MorphingPlatterView::createForPresentation(const std::shared_ptr<View> &sourceView) {
    if (!sourceView) {
        return nullptr;
    }
    std::shared_ptr<MorphingPlatterView> platter(new MorphingPlatterView());
    platter->buildAndAttach(sourceView, nullptr, true);
    return platter;
}

MorphingPlatterView::MorphingPlatterView() {
    setUserInteractionEnabled(false);
    layer()->setName("MorphingPlatterView");
    layer()->setCornerCurve(ipr::CornerCurve::Continuous);
    layer()->setShadowColor({0, 0, 0, 1});
    layer()->setShadowOffset({0, 0});
    layer()->setShadowRadius(shadowRadius);
    layer()->setShadowOpacity(0);

    collapsedClippingView_ = std::make_shared<View>();
    collapsedClippingView_->setUserInteractionEnabled(false);
    collapsedClippingView_->setClipsToBounds(true);
    collapsedClippingView_->layer()->setName("CollapsedClippingView");
    collapsedClippingView_->layer()->setCornerCurve(ipr::CornerCurve::Continuous);

    collapsedTransformView_ = std::make_shared<View>();
    collapsedTransformView_->setUserInteractionEnabled(false);
    collapsedTransformView_->layer()->setName("CollapsedTransformView");

    portalLayer_ = std::make_shared<ipr::PortalLayer>();
    collapsedTransformView_->layer()->addSublayer(portalLayer_);
}

MorphingPlatterView::~MorphingPlatterView() {
    if (portalLayer_) {
        portalLayer_->setSourceLayer(nullptr);
        portalLayer_->setHidesSourceLayer(false);
    }
    multiLayerAssertion_.reset();
}

void MorphingPlatterView::buildAndAttach(
    const std::shared_ptr<View> &sourceView, const std::shared_ptr<Window> &window, bool handedOff
) {
    handedOff_ = handedOff;
    addSubview(collapsedClippingView_);
    collapsedClippingView_->addSubview(collapsedTransformView_);

    sourceView_ = sourceView;
    const auto sourceBounds = sourceView->bounds();
    collapsedSize_ = sourceBounds.size;
    expandedSize_ = collapsedSize_;

    sourceRadii_ = sourceView->layer()->cornerRadii();
    targetCollapsedRadii_ = {
        std::max(minimumCornerRadius, sourceRadii_.topLeft),
        std::max(minimumCornerRadius, sourceRadii_.bottomLeft),
        std::max(minimumCornerRadius, sourceRadii_.bottomRight),
        std::max(minimumCornerRadius, sourceRadii_.topRight)
    };
    expandedRadii_ = {minimumCornerRadius, minimumCornerRadius, minimumCornerRadius, minimumCornerRadius};

    multiLayerAssertion_ = sourceView->takeMultiLayerAssertion();
    portalLayer_->setSourceLayer(sourceView->outermostLayer());
    portalLayer_->setHidesSourceLayer(true);

    setBounds({0, 0, collapsedSize_.width, collapsedSize_.height});
    if (window) {
        window->addSubview(shared_from_this());
        updateHighlightGeometry();
        applyHighlightVisualState();
    } else if (const auto sourceWindow = sourceView->window()) {
        if (const auto frame = currentSourceFrameInView(sourceWindow)) {
            lastSourceFrame_ = *frame;
        }
        applyCornerRadiiAndShadow();
        layoutMorphingContents();
    }
}

void MorphingPlatterView::setExpandedPreview(std::shared_ptr<View> previewView, ipr::Size targetSize) {
    if (expandedPreviewView_) {
        expandedPreviewView_->removeFromSuperview();
        expandedPreviewView_.reset();
    }
    if (!previewView || targetSize.width <= 0 || targetSize.height <= 0) {
        expandedSize_ = collapsedSize_;
        if (expandedClippingView_) {
            expandedClippingView_->setHidden(true);
        }
        layoutMorphingContents();
        applyCornerRadiiAndShadow();
        return;
    }
    if (!expandedClippingView_) {
        expandedClippingView_ = std::make_shared<View>();
        expandedClippingView_->setUserInteractionEnabled(false);
        expandedClippingView_->setClipsToBounds(true);
        expandedClippingView_->layer()->setName("ExpandedClippingView");
        expandedClippingView_->layer()->setCornerCurve(ipr::CornerCurve::Continuous);

        expandedTransformView_ = std::make_shared<View>();
        expandedTransformView_->setUserInteractionEnabled(false);
        expandedTransformView_->layer()->setName("ExpandedTransformView");
        expandedClippingView_->addSubview(expandedTransformView_);
        addSubview(expandedClippingView_);
    }
    expandedClippingView_->setHidden(false);
    expandedPreviewView_ = std::move(previewView);
    expandedSize_ = targetSize;
    const auto customRadii = expandedPreviewView_->layer()->cornerRadii();
    expandedRadii_ =
        hasPositiveRadius(customRadii)
            ? customRadii
            : ipr::CornerRadii{
                  minimumCornerRadius, minimumCornerRadius, minimumCornerRadius, minimumCornerRadius
              };
    expandedTransformView_->addSubview(expandedPreviewView_);
    expandedPreviewView_->setFrame({0, 0, expandedSize_.width, expandedSize_.height});
    expandedPreviewView_->layoutIfNeeded();
    layoutMorphingContents();
    applyCornerRadiiAndShadow();
}

void MorphingPlatterView::setHighlightProgress(double progress) {
    if (handedOff_ || ending_ || tornDown_) {
        return;
    }
    const double clamped = std::max(0.0, progress);
    if (!updateHighlightGeometry()) {
        tearDown();
        return;
    }
    const double maxEdge = std::max(collapsedSize_.width, collapsedSize_.height);
    const double liftScale =
        maxEdge > 0 ? std::max((maxEdge + highlightGrowthPoints) / maxEdge, highlightMinimumScale) : 1.0;
    scaleTarget_ = 1.0 + clamped * (liftScale - 1.0);
    shadowTarget_ = std::clamp(clamped, 0.0, 1.0) * shadowMaxOpacity;
    radiusTarget_ = std::clamp(clamped, 0.0, 1.0);
    offsetXTarget_ = 0;
    offsetYTarget_ = 0;
    setNeedsAnimationUpdate();
}

void MorphingPlatterView::setSecondaryHighlightState(double progress, ipr::Point targetOffset) {
    if (handedOff_ || ending_ || tornDown_) {
        return;
    }
    const double clamped = std::max(0.0, progress);
    if (!updateHighlightGeometry()) {
        tearDown();
        return;
    }
    scaleTarget_ = 1.0;
    shadowTarget_ = std::clamp(clamped, 0.0, 1.0) * secondaryHighlightShadowOpacity;
    radiusTarget_ = std::clamp(clamped, 0.0, 1.0);
    offsetXTarget_ = targetOffset.x;
    offsetYTarget_ = targetOffset.y;
    setNeedsAnimationUpdate();
}

void MorphingPlatterView::endHighlight(bool animated, std::function<void()> onFinish) {
    if (tornDown_ || handedOff_) {
        if (onFinish) {
            onFinish();
        }
        return;
    }
    onFinish_ = std::move(onFinish);
    if (!animated) {
        tearDown();
        return;
    }
    ending_ = true;
    scaleTarget_ = 1.0;
    shadowTarget_ = 0.0;
    radiusTarget_ = 0.0;
    offsetXTarget_ = 0.0;
    offsetYTarget_ = 0.0;
    setNeedsAnimationUpdate();
}

PlatterHandoffState MorphingPlatterView::prepareForHandOff() {
    if (!handedOff_ && !tornDown_) {
        updateHighlightGeometry();
    }
    handedOff_ = true;
    ending_ = false;
    timestamp_ = -1;
    onFinish_ = {};
    return {
        scale_,
        scaleVelocity_,
        std::clamp(shadowOpacity_, 0.0, 1.0),
        shadowVelocity_,
        std::clamp(radiusProgress_, 0.0, 1.0),
        radiusVelocity_,
        {offsetX_, offsetY_},
        lastSourceFrame_
    };
}

void MorphingPlatterView::setPresentationAppearance(
    double shadowOpacity, double radiusProgress, double expansionProgress
) {
    if (tornDown_) {
        return;
    }
    shadowOpacity_ = std::clamp(shadowOpacity, 0.0, 1.0);
    radiusProgress_ = std::clamp(radiusProgress, 0.0, 1.0);
    expansionProgress_ = std::clamp(expansionProgress, 0.0, 1.0);
    applyCornerRadiiAndShadow();
    layoutMorphingContents();
}

std::optional<ipr::Rect>
MorphingPlatterView::currentSourceFrameInView(const std::shared_ptr<View> &targetView) const {
    const auto source = sourceView_.lock();
    if (!source || !targetView || source->window() != targetView->window()) {
        return std::nullopt;
    }
    const auto sourceBounds = source->bounds();
    const auto center = source->convertPointToView(
        {sourceBounds.origin.x + sourceBounds.size.width / 2,
         sourceBounds.origin.y + sourceBounds.size.height / 2},
        targetView
    );
    if (!center) {
        return std::nullopt;
    }
    return ipr::Rect{
        center->x - sourceBounds.size.width / 2,
        center->y - sourceBounds.size.height / 2,
        sourceBounds.size.width,
        sourceBounds.size.height
    };
}

void MorphingPlatterView::tearDown() {
    if (tornDown_) {
        return;
    }
    tornDown_ = true;
    if (portalLayer_) {
        portalLayer_->setSourceLayer(nullptr);
        portalLayer_->setHidesSourceLayer(false);
    }
    multiLayerAssertion_.reset();
    if (expandedPreviewView_) {
        expandedPreviewView_->removeFromSuperview();
        expandedPreviewView_.reset();
    }
    const auto lifetime = weak_from_this().lock();
    removeFromSuperview();
    if (auto handler = std::move(onFinish_)) {
        handler();
    }
}

void MorphingPlatterView::layoutSubviews() {
    View::layoutSubviews();
    if (tornDown_) {
        return;
    }
    if (!handedOff_) {
        updateHighlightGeometry();
    } else {
        layoutMorphingContents();
    }
}

bool MorphingPlatterView::updateHighlightGeometry() {
    const auto window = this->window();
    const auto frame = currentSourceFrameInView(window);
    if (!frame) {
        return false;
    }
    lastSourceFrame_ = *frame;
    collapsedSize_ = frame->size;
    if (!expandedPreviewView_) {
        expandedSize_ = collapsedSize_;
    }
    setBounds({0, 0, collapsedSize_.width, collapsedSize_.height});
    setCenter(
        {frame->origin.x + frame->size.width / 2 + offsetX_,
         frame->origin.y + frame->size.height / 2 + offsetY_}
    );
    layoutMorphingContents();
    return true;
}

void MorphingPlatterView::applyHighlightVisualState() {
    setTransform(scaleTransform(std::max(0.01, scale_)));
    applyCornerRadiiAndShadow();
}

void MorphingPlatterView::applyCornerRadiiAndShadow() {
    layer()->setShadowOpacity(static_cast<float>(std::clamp(shadowOpacity_, 0.0, 1.0)));
    const ipr::CornerRadii collapsed =
        lerpRadii(sourceRadii_, targetCollapsedRadii_, std::clamp(radiusProgress_, 0.0, 1.0));
    const ipr::CornerRadii radii =
        expandedPreviewView_ ? lerpRadii(collapsed, expandedRadii_, std::clamp(expansionProgress_, 0.0, 1.0))
                             : collapsed;
    layer()->setCornerRadii(radii);
    if (collapsedClippingView_) {
        collapsedClippingView_->layer()->setCornerRadii(radii);
    }
    if (expandedClippingView_) {
        expandedClippingView_->layer()->setCornerRadii(radii);
    }
}

void MorphingPlatterView::layoutMorphingContents() {
    const auto size = bounds().size;
    collapsedClippingView_->setFrame({0, 0, size.width, size.height});
    collapsedTransformView_->setBounds({0, 0, collapsedSize_.width, collapsedSize_.height});
    collapsedTransformView_->setCenter({size.width / 2, size.height / 2});
    portalLayer_->setFrame({0, 0, collapsedSize_.width, collapsedSize_.height});

    if (expandedPreviewView_ && collapsedSize_.width > 0 && collapsedSize_.height > 0 &&
        expandedSize_.width > 0 && expandedSize_.height > 0) {
        // Scale both collapsed and expanded contents uniformly to fill the morphing platter bounds
        // without aspect distortion or empty edge gaps, converging to exact 1:1 at both endpoints.
        const double collapsedScale =
            std::max(size.width / collapsedSize_.width, size.height / collapsedSize_.height);
        const double expandedScale =
            std::max(size.width / expandedSize_.width, size.height / expandedSize_.height);

        collapsedTransformView_->setTransform(scaleTransform(std::max(0.01, collapsedScale)));
        collapsedClippingView_->setAlpha(std::clamp(1.0 - expansionProgress_, 0.0, 1.0));

        expandedClippingView_->setFrame({0, 0, size.width, size.height});
        expandedTransformView_->setBounds({0, 0, expandedSize_.width, expandedSize_.height});
        expandedTransformView_->setCenter({size.width / 2, size.height / 2});
        expandedTransformView_->setTransform(scaleTransform(std::max(0.01, expandedScale)));
        expandedPreviewView_->setFrame({0, 0, expandedSize_.width, expandedSize_.height});
        expandedClippingView_->setAlpha(std::clamp(expansionProgress_, 0.0, 1.0));
    } else {
        collapsedTransformView_->setTransform({});
        collapsedClippingView_->setAlpha(1.0);
    }
}

bool MorphingPlatterView::advanceAnimations(double timestamp) {
    if (handedOff_ || tornDown_) {
        return false;
    }
    if (!updateHighlightGeometry()) {
        tearDown();
        return false;
    }
    const double delta = timestamp_ < 0 ? 0 : std::clamp(timestamp - timestamp_, 0.0, 0.1);
    timestamp_ = timestamp;
    bool pending = false;
    pending |= advanceSpringChannel(scale_, scaleVelocity_, scaleTarget_, delta, 0.0005);
    pending |= advanceSpringChannel(shadowOpacity_, shadowVelocity_, shadowTarget_, delta, 0.001);
    pending |= advanceSpringChannel(radiusProgress_, radiusVelocity_, radiusTarget_, delta, 0.001);
    pending |= advanceSpringChannel(offsetX_, offsetXVelocity_, offsetXTarget_, delta, 0.05);
    pending |= advanceSpringChannel(offsetY_, offsetYVelocity_, offsetYTarget_, delta, 0.05);
    updateHighlightGeometry();
    applyHighlightVisualState();
    if (!pending) {
        timestamp_ = -1;
        if (ending_) {
            tearDown();
            return false;
        }
    }
    return pending;
}

} // namespace uiui::detail::contextMenu
