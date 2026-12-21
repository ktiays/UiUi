//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Controllers/Presentation/PresentationController.h"
#include "UiUi/Controllers/ViewController.h"
#include "Source/Controllers/Transition/Internal/TransitionView.h"

namespace uiui {
PresentationController::PresentationController(
    std::shared_ptr<ViewController> presented,
    std::shared_ptr<ViewController> presenting,
    PresentationStyle style
)
    : presented_(presented), presenting_(presenting), style_(style) {}

std::shared_ptr<View> PresentationController::containerView() const {
    return container_;
}

std::shared_ptr<View> PresentationController::presentedView() const {
    auto controller = presented_.lock();
    return controller ? controller->view() : nullptr;
}

ipr::Rect PresentationController::frameOfPresentedViewInContainerView() const {
    return container_ ? container_->bounds() : ipr::Rect{};
}

bool PresentationController::shouldRemovePresentersView() const {
    return style_ == PresentationStyle::FullScreen;
}
} // namespace uiui
