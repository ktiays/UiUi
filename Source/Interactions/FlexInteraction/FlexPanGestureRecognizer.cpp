//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//
#include "Source/Interactions/FlexInteraction/FlexPanGestureRecognizer.h"
#include "UiUi/Views/View/View.h"

namespace uiui::detail {
FlexPanGestureRecognizer::FlexPanGestureRecognizer() {
    setCancelsTouchesInView(false);
    setDelaysTouchesEnded(false);
}

bool FlexPanGestureRecognizer::canPrevent(const std::shared_ptr<GestureRecognizer> &) const {
    return false;
}

bool FlexPanGestureRecognizer::canBePreventedBy(const std::shared_ptr<GestureRecognizer> &) const {
    return false;
}

bool FlexPanGestureRecognizer::canCancel(const std::shared_ptr<GestureRecognizer> &) const {
    return false;
}

// The initial location is kept in root coordinates (UIKit: the window's), the coordinates of
// -locationInView:nil.
std::optional<ipr::Point>
FlexPanGestureRecognizer::translationInView(const std::shared_ptr<View> &view) const {
    if (!initialTouchLocation_) {
        return ipr::Point{};
    }
    auto initial = std::optional(*initialTouchLocation_);
    if (view) {
        auto root = view;
        while (const auto parent = root->superview()) {
            root = parent;
        }
        initial = root->convertPointToView(*initialTouchLocation_, view);
    }
    if (!initial) {
        return ipr::Point{};
    }
    const auto location = locationInView(view);
    if (!location) {
        return std::nullopt;
    }
    return ipr::Point{location->x - initial->x, location->y - initial->y};
}

void FlexPanGestureRecognizer::touchesBegan(const Touches &, const Event &) {
    initialTouchLocation_ = locationInView(nullptr);
    setState(GestureState::Began);
}

void FlexPanGestureRecognizer::touchesMoved(const Touches &, const Event &) {}

void FlexPanGestureRecognizer::touchesEnded(const Touches &, const Event &) {
    setState(GestureState::Ended);
}

void FlexPanGestureRecognizer::touchesCancelled(const Touches &, const Event &) {
    setState(GestureState::Cancelled);
}

void FlexPanGestureRecognizer::reset() {
    initialTouchLocation_.reset();
}

} // namespace uiui::detail
