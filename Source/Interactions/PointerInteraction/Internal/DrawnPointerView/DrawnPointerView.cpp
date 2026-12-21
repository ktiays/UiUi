//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Interactions/PointerInteraction/Internal/DrawnPointerView/DrawnPointerView.h"
#include <algorithm>
#include <cmath>

namespace uiui::detail {
namespace {
// A frame step longer than this is treated as a pause (the display link slept), not as elapsed time.
constexpr double maximumStep = 1.0 / 30;
} // namespace

bool DrawnPointerView::Channel::advance(const Spring &spring, double delta) {
    if (delta > 0) {
        spring.update(value, velocity, target, delta);
    }
    if (std::abs(value - target) < 0.01 && std::abs(velocity) < 0.1) {
        value = target;
        velocity = 0;
        return false;
    }
    return true;
}

DrawnPointerView::DrawnPointerView() {
    setUserInteractionEnabled(false);
    layer()->setName("DrawnPointerView");
    layer()->setCornerCurve(ipr::CornerCurve::Continuous);
    layer()->setOpacity(0);
}

void DrawnPointerView::setTarget(const Target &target) {
    if (target.mode != target_.mode) {
        framesInMode_ = 0;
    }
    target_ = target;
    const bool visible = target.mode != Mode::Hidden;
    if (visible) {
        // The first time the pointer shows, or after it was hidden, it appears at its place.
        const bool appears = !placed_ || alpha_.value <= 0.01;
        centerX_.target = target.center.x;
        centerY_.target = target.center.y;
        width_.target = target.size.width;
        height_.target = target.size.height;
        cornerRadius_.target = target.cornerRadius;
        scale_.target = target.scale;
        if (appears || target.geometryResponse <= 0) {
            for (auto *channel : {&centerX_, &centerY_, &width_, &height_, &cornerRadius_, &scale_}) {
                channel->value = channel->target;
                channel->velocity = 0;
            }
        }
        if (target.followsPointer) {
            centerX_.value = target.center.x;
            centerY_.value = target.center.y;
            centerX_.velocity = 0;
            centerY_.velocity = 0;
        }
        placed_ = true;
    }
    alpha_.target = visible ? target.alpha : 0;
    setBackgroundColor(target.fill);
    apply();
    setNeedsAnimationUpdate();
}

bool DrawnPointerView::advanceAnimations(double timestamp) {
    double delta = lastTimestamp_ ? timestamp - *lastTimestamp_ : 0;
    lastTimestamp_ = timestamp;
    delta = std::clamp(delta, 0.0, maximumStep);
    ++framesInMode_;
    const auto geometry = target_.geometryResponse > 0
                              ? Spring::fromResponse(target_.geometryResponse, target_.geometryDampingRatio)
                              : Spring::fromResponse(0.001, 1);
    const auto fade = Spring::fromResponse(std::max(target_.alphaResponse, 0.001), target_.alphaDampingRatio);
    bool running = false;
    for (auto *channel : {&centerX_, &centerY_, &width_, &height_, &cornerRadius_, &scale_}) {
        running = channel->advance(geometry, delta) || running;
    }
    running = alpha_.advance(fade, delta) || running;
    apply();
    if (!running) {
        lastTimestamp_.reset();
    }
    return running;
}

void DrawnPointerView::apply() {
    const double width = std::max(width_.value, 0.0);
    const double height = std::max(height_.value, 0.0);
    setBounds({0, 0, width, height});
    setCenter({centerX_.value, centerY_.value});
    layer()->setCornerRadius(std::clamp(cornerRadius_.value, 0.0, std::min(width, height) * 0.5));
    const double scale = scale_.value;
    setTransform(ipr::Transform3D::scale(scale, scale));
    setAlpha(std::clamp(alpha_.value, 0.0, 1.0));
}

} // namespace uiui::detail
