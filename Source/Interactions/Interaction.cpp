//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Interactions/Interaction.h"
#include "UiUi/Views/View/View.h"
#include "Source/Animation/ViewAnimation/Internal/ViewAnimationState.h"
#include <algorithm>
#include <stdexcept>

namespace uiui {
void Interaction::setNeedsAnimationUpdate() {
    animationPending_ = true;
    if (const auto host = view()) {
        host->setNeedsAnimationUpdate();
    }
}

void Interaction::setTransformContribution(std::optional<ipr::Transform3D> transform) {
    if (const auto host = view()) {
        host->updateInteractionTransform(shared_from_this(), transform);
    }
}

void View::setTransform(ipr::Transform3D transform) {
    const auto lifetime = shared_from_this();
    detail::ViewAnimationState::record(
        *this, detail::AnimatedProperty::Transform, this->transform(), transform
    );
    if (interactionBaseTransform_) {
        interactionBaseTransform_ = transform;
        applyInteractionTransforms();
    } else {
        outermostLayer()->setTransform(transform);
    }
    detail::ViewAnimationState::presentRunningAnimation(*this, detail::AnimatedProperty::Transform);
}

void View::updateInteractionTransform(
    const std::shared_ptr<Interaction> &interaction, std::optional<ipr::Transform3D> transform
) {
    std::erase_if(interactionTransforms_, [&](const auto &entry) {
        return entry.first.expired() || entry.first.lock() == interaction;
    });
    if (transform) {
        if (!interactionBaseTransform_) {
            interactionBaseTransform_ = outermostLayer()->transform();
        }
        interactionTransforms_.emplace_back(interaction, *transform);
    }
    applyInteractionTransforms();
}

void View::applyInteractionTransforms() {
    if (!interactionBaseTransform_) {
        return;
    }
    auto result = *interactionBaseTransform_;
    // Stable attachment order, independent of which interaction updated last.
    for (const auto &interaction : interactions_) {
        for (const auto &entry : interactionTransforms_) {
            if (entry.first.lock() != interaction) {
                continue;
            }
            result = result.concatenated(entry.second);
        }
    }
    outermostLayer()->setTransform(result);
    if (interactionTransforms_.empty()) {
        interactionBaseTransform_.reset();
    }
}

void Interaction::moveTo(const std::shared_ptr<View> &destination) {
    pendingView_ = destination;
    if (moving_) {
        return;
    }
    const auto lifetime = shared_from_this();
    moving_ = true;
    try {
        while (pendingView_) {
            auto next = *pendingView_;
            pendingView_.reset();
            auto previous = view();
            if (previous == next) {
                continue;
            }
            if (previous) {
                std::erase(previous->interactions_, lifetime);
                willMoveToView(nullptr);
                previous->updateInteractionTransform(lifetime, std::nullopt);
                view_.reset();
                animationPending_ = false;
                didMoveToView(nullptr);
            }
            // A lifecycle callback may have requested a different destination.
            if (pendingView_) {
                continue;
            }
            if (next) {
                next->interactions_.push_back(lifetime);
                willMoveToView(next);
                view_ = next;
                didMoveToView(next);
                if (animationPending_) {
                    next->setNeedsAnimationUpdate();
                }
            }
        }
    } catch (...) {
        moving_ = false;
        pendingView_.reset();
        throw;
    }
    moving_ = false;
}

void Interaction::detachAfterViewDestruction() {
    moving_ = true;
    view_.reset();
    animationPending_ = false;
    willMoveToView(nullptr);
    didMoveToView(nullptr);
    moving_ = false;
    if (pendingView_) {
        const auto destination = *pendingView_;
        moveTo(destination);
    }
}

void View::addInteraction(std::shared_ptr<Interaction> interaction) {
    if (!interaction) {
        throw std::invalid_argument("Interaction must not be null");
    }
    interaction->moveTo(shared_from_this());
}

void View::removeInteraction(const std::shared_ptr<Interaction> &interaction) {
    if (!interaction) {
        throw std::invalid_argument("Interaction must not be null");
    }
    if (std::find(interactions_.begin(), interactions_.end(), interaction) != interactions_.end()) {
        interaction->moveTo(nullptr);
    }
}

void View::setInteractions(std::vector<std::shared_ptr<Interaction>> interactions) {
    for (const auto &interaction : interactions) {
        if (!interaction) {
            throw std::invalid_argument("Interaction must not be null");
        }
    }
    const auto previous = interactions_;
    for (const auto &interaction : previous) {
        removeInteraction(interaction);
    }
    for (const auto &interaction : interactions) {
        addInteraction(interaction);
    }
}
} // namespace uiui
