//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Interactions/PassthroughScrollInteraction/PassthroughScrollInteraction.h"
#include "Source/Interactions/PassthroughScrollInteraction/PassthroughGateGestureRecognizer.h"
#include "UiUi/Application/Window.h"

namespace uiui::detail {
PassthroughScrollInteraction::PassthroughScrollInteraction()
    : passthrough_(std::make_shared<PassthroughScrollGestureRecognizer>()),
      gate_(std::make_shared<PassthroughGateGestureRecognizer>()) {
    const auto shouldReceive = [this](const PointerEvent &event) {
        return shouldInteract_ && shouldInteract_(event.location);
    };
    passthrough_->setShouldReceive(shouldReceive);
    gate_->setShouldReceive(shouldReceive);
    passthrough_->setSimultaneousRecognition([](auto) { return true; });
    gate_->setSimultaneousRecognition([](auto) { return true; });
}

PassthroughScrollInteraction::~PassthroughScrollInteraction() {
    attachToWindow(nullptr);
}

void PassthroughScrollInteraction::setEatsTouches(bool eats) {
    eatsTouches_ = eats;
    gate_->setEatsTouches(eats);
}

void PassthroughScrollInteraction::didMoveToView(const std::shared_ptr<View> &view) {
    attachToWindow(view ? view->window() : nullptr);
}

void PassthroughScrollInteraction::didMoveToWindow(
    const std::shared_ptr<Window> &, const std::shared_ptr<Window> &newWindow
) {
    attachToWindow(newWindow);
}

void PassthroughScrollInteraction::attachToWindow(const std::shared_ptr<Window> &window) {
    // Both recognizers belong to the window.
    const auto current = window_.lock();
    if (current == window) {
        return;
    }
    if (current) {
        current->removeGestureRecognizer(passthrough_);
        current->removeGestureRecognizer(gate_);
    }
    window_ = window;
    if (window) {
        // The lazily created recognizer targets the interaction; a repeated registration adds nothing.
        passthrough_->addTarget(
            std::static_pointer_cast<PassthroughScrollInteraction>(shared_from_this()),
            &PassthroughScrollInteraction::handlePassthroughRecognizer
        );
        window->addGestureRecognizer(passthrough_);
        window->addGestureRecognizer(gate_);
    }
}

// An Ended recognizer reports its end reason. Departure: UIKit sends the end to the main queue
// (dispatch_async) with the recognizer's location; UiUi handles it at once with the recognizer's start
// location, as before.
void PassthroughScrollInteraction::handlePassthroughRecognizer(
    PassthroughScrollGestureRecognizer &recognizer
) {
    if (recognizer.state() == GestureState::Ended) {
        handleEnd(recognizer.endReason(), recognizer.startLocation());
    }
}

void PassthroughScrollInteraction::handleEnd(PassthroughEndReason reason, ipr::Point location) {
    const auto gate = gate_;
    const bool eatsTouches = eatsTouches_;
    const auto didRecognize = didRecognize_;
    const auto recognized = [&] { return didRecognize && didRecognize(reason, location); };
    switch (reason) {
        case PassthroughEndReason::Drag:
        case PassthroughEndReason::SecondaryButton:
            if (recognized()) {
                gate->open();
            } else {
                gate->endClosed();
            }
            return;
        case PassthroughEndReason::ModifiedTap:
        case PassthroughEndReason::Tap:
            if (recognized() && !eatsTouches) {
                gate->open();
            } else {
                gate->endClosed();
            }
            return;
        case PassthroughEndReason::None:
        case PassthroughEndReason::Hold:
            gate->endClosed();
            return;
    }
}
} // namespace uiui::detail
