//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Controllers/Transition/AnimatedTransitioning.h"
#include "UiUi/Controllers/Presentation/PresentationController.h"

namespace uiui {
class TransitioningDelegate {
    public:
    virtual ~TransitioningDelegate() = default;

    virtual std::shared_ptr<AnimatedTransitioning> animationControllerForPresentedController(
        const std::shared_ptr<ViewController> &presented,
        const std::shared_ptr<ViewController> &presenting,
        const std::shared_ptr<ViewController> &source
    ) {
        return nullptr;
    }

    virtual std::shared_ptr<AnimatedTransitioning>
    animationControllerForDismissedController(const std::shared_ptr<ViewController> &dismissed) {
        return nullptr;
    }

    virtual std::shared_ptr<InteractiveTransitioning>
    interactionControllerForPresentation(const std::shared_ptr<AnimatedTransitioning> &animator) {
        return nullptr;
    }

    virtual std::shared_ptr<InteractiveTransitioning>
    interactionControllerForDismissal(const std::shared_ptr<AnimatedTransitioning> &animator) {
        return nullptr;
    }

    virtual std::shared_ptr<PresentationController> presentationControllerForPresentedController(
        const std::shared_ptr<ViewController> &presented,
        const std::shared_ptr<ViewController> &presenting,
        const std::shared_ptr<ViewController> &source
    ) {
        return nullptr;
    }
};
} // namespace uiui
