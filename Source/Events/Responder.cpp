//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Events/Responder.h"
#include "UiUi/Application/Window.h"
#include <unordered_set>

namespace uiui {
std::shared_ptr<Responder> Responder::nextResponder() const {
    return nullptr;
}

std::shared_ptr<Window> Responder::window() const {
    auto next = nextResponder();
    return next ? next->window() : nullptr;
}

bool Responder::becomeFirstResponder() {
    auto owner = window();
    return owner && owner->setFirstResponder(shared_from_this());
}

bool Responder::resignFirstResponder() {
    auto owner = window();
    return !isFirstResponder() || (owner && owner->setFirstResponder(nullptr));
}

bool Responder::isFirstResponder() const {
    auto owner = window();
    return owner && owner->firstResponder().get() == this;
}

bool Responder::handleKeyEvent(const KeyEvent &) {
    return false;
}

bool Responder::canPerformAction(std::string_view, const std::shared_ptr<Responder> &) const {
    return false;
}

void Responder::performAction(std::string_view, const std::shared_ptr<Responder> &, const Event *) {}

bool Responder::sendAction(
    std::string_view action,
    const std::shared_ptr<Responder> &target,
    const std::shared_ptr<Responder> &sender,
    const Event *event
) {
    if (target) {
        if (!target->canPerformAction(action, sender)) {
            return false;
        }
        target->performAction(action, sender, event);
        return true;
    }
    auto owner = sender ? sender->window() : nullptr;
    auto current = owner ? owner->firstResponder() : nullptr;
    if (!current) {
        current = sender;
    }
    std::unordered_set<const Responder *> visited;
    while (current && visited.insert(current.get()).second) {
        if (current->canPerformAction(action, sender)) {
            current->performAction(action, sender, event);
            return true;
        }
        current = current->nextResponder();
    }
    return false;
}

void Responder::touchesBegan(const Touches &touches, const Event &event) {
    if (auto next = event.nextResponder(this)) {
        next->touchesBegan(touches, event);
    }
}

void Responder::touchesMoved(const Touches &touches, const Event &event) {
    if (auto next = event.nextResponder(this)) {
        next->touchesMoved(touches, event);
    }
}

void Responder::touchesEnded(const Touches &touches, const Event &event) {
    if (auto next = event.nextResponder(this)) {
        next->touchesEnded(touches, event);
    }
}

void Responder::touchesCancelled(const Touches &touches, const Event &event) {
    if (auto next = event.nextResponder(this)) {
        next->touchesCancelled(touches, event);
    }
}
} // namespace uiui
