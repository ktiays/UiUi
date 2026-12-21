//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Controllers/Transition/PercentDrivenInteractiveTransition.h"
#include <cmath>
#include <stdexcept>

namespace uiui {
void PercentDrivenInteractiveTransition::startInteractiveTransition(
    const std::shared_ptr<TransitionContext> &context
) {
    if (auto active = context_.lock(); active && !active->isCompleted()) {
        throw std::logic_error("An interaction controller can drive only one transition");
    }
    context_ = context;
    context->startAnimation();
}

void PercentDrivenInteractiveTransition::update(double progress) {
    if (auto context = context_.lock()) {
        context->updateInteractiveTransition(progress);
    }
}

void PercentDrivenInteractiveTransition::finish() {
    if (auto context = context_.lock()) {
        context->finishInteractiveTransition(speed_);
    }
}

void PercentDrivenInteractiveTransition::cancel() {
    if (auto context = context_.lock()) {
        context->cancelInteractiveTransition(speed_);
    }
}

void PercentDrivenInteractiveTransition::setCompletionSpeed(double speed) {
    if (!std::isfinite(speed) || speed <= 0) {
        throw std::invalid_argument("Completion speed must be positive");
    }
    speed_ = speed;
}

double PercentDrivenInteractiveTransition::percentComplete() const {
    if (auto context = context_.lock()) {
        return context->percentComplete();
    }
    return 0;
}
} // namespace uiui
