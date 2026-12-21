//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Controllers/Transition/Internal/TransitionView.h"

namespace uiui {
bool TransitionView::advanceAnimations(double timestamp) {
    auto current = context_.lock();

    return current && current->advance(timestamp);
}

void TransitionView::layoutSubviews() {
    auto controller = presentation_.lock();

    if (controller) {
        controller->containerViewWillLayoutSubviews();
    }
    auto current = context_.lock();

    if (current && !current->isCompleted() && current->containerBounds_ != bounds()) {
        current->containerBounds_ = bounds();
        current->fromFinal_ = bounds();
        current->toFinal_ = bounds();
        if (childFrame_) {
            current->fromFinal_ = childFrame_(current->viewControllerForKey(TransitionKey::From));
            current->toFinal_ = childFrame_(current->viewControllerForKey(TransitionKey::To));
        }
        if (controller) {
            if (current->operation() == TransitionOperation::Present) {
                current->toFinal_ = controller->frameOfPresentedViewInContainerView();
            } else {
                current->fromFinal_ = controller->frameOfPresentedViewInContainerView();
            }
        }
        current->applyProgress(current->percentComplete());
    } else if ((!current || current->isCompleted()) && controller) {
        if (auto content = controller->presentedView()) {
            content->setFrame(controller->frameOfPresentedViewInContainerView());
        }
    }
    if (controller) {
        controller->containerViewDidLayoutSubviews();
    }
}
} // namespace uiui
