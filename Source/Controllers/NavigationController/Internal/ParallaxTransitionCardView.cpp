//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Controllers/NavigationController/Internal/ParallaxTransitionCardView.h"
#include "Source/Controllers/NavigationController/Internal/VisualEffectBackdropView.h"
#include <cmath>

namespace uiui {
namespace {
constexpr double shadowRadius = 12;
constexpr double shadowOpacity = 0.04;
} // namespace

ParallaxTransitionCardView::ParallaxTransitionCardView() : contentView_(std::make_shared<View>()) {
    layer()->setName("ParallaxTransitionCard");
    layer()->setShadowColor(ipr::Color{0, 0, 0, 1});
    layer()->setShadowRadius(shadowRadius);
    layer()->setShadowPathIsBounds(true);
}

const std::shared_ptr<View> &ParallaxTransitionCardView::contentView() {
    if (!contentView_->superview()) {
        // The content view fills the card (autoresizing mask 18: flexible width and height) and
        // clips.
        contentView_->setClipsToBounds(true);
        contentView_->setFrame({0, 0, bounds().size.width, bounds().size.height});
        addSubview(contentView_);
    }
    return contentView_;
}

ParallaxTransitionCardView::~ParallaxTransitionCardView() = default;

void ParallaxTransitionCardView::setRoundsCorners(bool roundsCorners) {
    roundsCorners_ = roundsCorners;
    setNeedsUpdateProperties();
}

void ParallaxTransitionCardView::setHasShadow(bool hasShadow) {
    hasShadow_ = hasShadow;
    setNeedsUpdateProperties();
}

void ParallaxTransitionCardView::setNeedsUpdateProperties() {
    needsUpdateProperties_ = true;
    setNeedsLayout();
}

void ParallaxTransitionCardView::updateProperties() {
    needsUpdateProperties_ = false;
    ipr::CornerRadii radii;
    const auto container = superview();
    if (roundsCorners_ && container) {
        // The superview's concentric radius for each corner: 1 top left, 2 top right, 4 bottom
        // left, 8 bottom right.
        radii.topLeft = container->containerConcentricRadiusForCorner(CornerMask::MinXMinY);
        radii.topRight = container->containerConcentricRadiusForCorner(CornerMask::MaxXMinY);
        radii.bottomLeft = container->containerConcentricRadiusForCorner(CornerMask::MinXMaxY);
        radii.bottomRight = container->containerConcentricRadiusForCorner(CornerMask::MaxXMaxY);
    }
    // UIView.cornerConfiguration applies fixed radii with continuous corners to the card, its
    // content view and its backdrop view (all read cornerCurve continuous on a live card).
    for (const auto &target : {layer(), contentView()->layer()}) {
        target->setCornerCurve(ipr::CornerCurve::Continuous);
        target->setCornerRadii(radii);
    }
    if (backdropView_) {
        backdropView_->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
        backdropView_->layer()->setCornerRadii(radii);
    }
    layer()->setShadowOpacity(hasShadow_ ? shadowOpacity : 0);
}

void ParallaxTransitionCardView::setBackdropCaptureGroup(std::optional<std::string> group) {
    if (!group) {
        if (backdropView_) {
            backdropView_->removeFromSuperview();
        }
        backdropView_.reset();
        return;
    }
    if (!backdropView_) {
        backdropView_ = std::make_shared<VisualEffectBackdropView>();
        backdropView_->setFrame(bounds());
    }
    backdropView_->setCaptureGroup(std::move(group));
    // The corner configuration clips the backdrop to the card's rounded shape.
    backdropView_->setClipsToBounds(true);
    backdropView_->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
    backdropView_->layer()->setCornerRadii(layer()->cornerRadii());
    insertSubview(backdropView_, 0);
}

void ParallaxTransitionCardView::layoutSubviews() {
    View::layoutSubviews();
    const auto bounds = this->bounds();
    const bool resized = contentView()->bounds().size != bounds.size;
    contentView()->setFrame({0, 0, bounds.size.width, bounds.size.height});
    if (backdropView_) {
        backdropView_->setFrame({0, 0, bounds.size.width, bounds.size.height});
    }
    if (needsUpdateProperties_ || resized) {
        updateProperties();
    }
}
} // namespace uiui
