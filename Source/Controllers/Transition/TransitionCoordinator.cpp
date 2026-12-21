//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Controllers/Transition/TransitionCoordinator.h"

namespace uiui {
bool TransitionCoordinator::animateAlongsideTransition(Animation animation, Callback completion) {
    auto current = context_.lock();
    if (!current || current->isCompleted()) {
        return false;
    }
    if (animation) {
        animations_.push_back(std::move(animation));
    }
    if (completion) {
        completions_.push_back(std::move(completion));
    }
    return true;
}

bool TransitionCoordinator::notifyWhenInteractionChanges(Callback callback) {
    auto current = context_.lock();
    if (!current || !callback || current->isCompleted() ||
        (!current->isInteractive() && current->state() != TransitionState::Preparing)) {
        return false;
    }
    interactionCallbacks_.push_back(std::move(callback));
    return true;
}

void TransitionCoordinator::sample(double progress) {
    auto current = context_.lock();
    const auto callbacks = animations_;
    for (const auto &callback : callbacks) {
        if (current->isCompleted()) {
            break;
        }
        callback(*current, progress);
    }
}

void TransitionCoordinator::interactionChanged() {
    auto current = context_.lock();
    auto callbacks = std::move(interactionCallbacks_);
    for (const auto &callback : callbacks) {
        callback(*current);
    }
}

void TransitionCoordinator::complete() {
    auto current = context_.lock();
    animations_.clear();
    interactionCallbacks_.clear();
    auto callbacks = std::move(completions_);
    for (const auto &callback : callbacks) {
        callback(*current);
    }
}
} // namespace uiui
