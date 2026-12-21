//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Menus/ContextMenuInteraction/Internal/ClickPresentationInteraction/ClickPresentationInteraction.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Views/View/View.h"

namespace uiui::detail::contextMenu {

std::shared_ptr<ClickPresentationInteraction>
ClickPresentationInteraction::create(const std::shared_ptr<ClickPresentationInteractionDelegate> &delegate) {
    std::shared_ptr<ClickPresentationInteraction> interaction(new ClickPresentationInteraction());
    interaction->delegate_ = delegate;
    return interaction;
}

ClickPresentationInteraction::~ClickPresentationInteraction() {
    endHighlightEffect(false);
}

void ClickPresentationInteraction::setDrivers(std::vector<std::shared_ptr<ClickInteractionDriver>> drivers) {
    endHighlightEffect(false);
    for (const auto &driver : drivers_) {
        driver->setView(nullptr);
    }
    drivers_ = std::move(drivers);
    activeDriver_.reset();
    state_ = State::Possible;
    const auto view = view_.lock();
    for (const auto &driver : drivers_) {
        driver->setDelegate(shared_from_this());
        driver->setView(view);
    }
}

void ClickPresentationInteraction::setView(const std::shared_ptr<View> &view) {
    if (!view) {
        endHighlightEffect(false);
        activeDriver_.reset();
        state_ = State::Possible;
    }
    view_ = view;
    for (const auto &driver : drivers_) {
        driver->setView(view);
    }
}

void ClickPresentationInteraction::cancelInteraction() {
    endHighlightEffect(false);
    if (const auto driver = activeDriver_.lock()) {
        driver->cancelInteraction();
    }
    activeDriver_.reset();
    state_ = State::Possible;
}

void ClickPresentationInteraction::presentationDidDismiss() {
    if (state_ == State::Presented) {
        state_ = State::Possible;
    }
}

unsigned ClickPresentationInteraction::activatedDriverStyle() const {
    const auto driver = activeDriver_.lock();
    return driver ? driver->driverStyle() : 0;
}

std::optional<ipr::Point>
ClickPresentationInteraction::locationInView(const std::shared_ptr<View> &view) const {
    if (const auto driver = activeDriver_.lock()) {
        return driver->locationInCoordinateSpace(view);
    }
    return ipr::Point{};
}

void ClickPresentationInteraction::beginHighlightEffectIfNeeded(ClickInteractionDriver &driver) {
    if (driver.driverStyle() != 0) {
        return;
    }
    endHighlightEffect(false);
    const auto owner = view_.lock();
    const auto window = owner ? owner->window() : nullptr;
    const auto delegate = delegate_.lock();
    if (!window || !delegate) {
        return;
    }
    const auto primary = delegate->previewSourceForClickPresentationInteraction(*this);
    if (!primary || primary->window() != window) {
        return;
    }
    const auto secondaries = delegate->secondaryPreviewSourcesForClickPresentationInteraction(*this);
    activeEffect_ = GravityWellEffect::create(primary, secondaries, window);
}

void ClickPresentationInteraction::endHighlightEffect(bool animated) {
    if (!activeEffect_) {
        return;
    }
    auto effect = std::move(activeEffect_);
    effect->end(animated);
}

void ClickPresentationInteraction::clickDriverShouldBegin(
    ClickInteractionDriver &driver, const std::function<void(ClickInteractionDriverBeginResult)> &completion
) {
    const auto delegate = delegate_.lock();
    if (!delegate) {
        completion(ClickInteractionDriverBeginResult::Cancel);
        return;
    }
    endHighlightEffect(false);
    activeDriver_ = driver.weak_from_this();
    const auto view = view_.lock();
    const auto location = driver.locationInCoordinateSpace(view).value_or(ipr::Point{});
    const auto weak = weak_from_this();
    const auto weakDriver = driver.weak_from_this();
    delegate->interactionShouldBeginAtPoint(location, [weak, weakDriver, completion](bool begins) {
        const auto self = weak.lock();
        const auto strongDriver = weakDriver.lock();
        if (!self || !strongDriver || !begins) {
            if (self && self->activeDriver_.lock() == strongDriver) {
                self->state_ = State::Possible;
            }
            completion(ClickInteractionDriverBeginResult::Cancel);
            return;
        }
        self->state_ = State::Highlighting;
        self->beginHighlightEffectIfNeeded(*strongDriver);
        completion(ClickInteractionDriverBeginResult::Begin);
    });
}

void ClickPresentationInteraction::clickDriverDidUpdateHighlightProgress(
    ClickInteractionDriver &driver, double progress
) {
    if (activeDriver_.lock().get() != &driver || state_ != State::Highlighting) {
        return;
    }
    if (activeEffect_) {
        activeEffect_->updateWithProgress(progress);
    }
}

void ClickPresentationInteraction::clickDriverDidPerformEvent(
    ClickInteractionDriver &driver, ClickInteractionDriverEvent event
) {
    if (activeDriver_.lock().get() != &driver) {
        return;
    }
    const auto delegate = delegate_.lock();
    if (!delegate) {
        endHighlightEffect(false);
        return;
    }
    const bool shouldPresent =
        (!driver.presentsOnClickedUp() && event == ClickInteractionDriverEvent::ClickedDown) ||
        (driver.presentsOnClickedUp() && event == ClickInteractionDriverEvent::ClickedUp);
    if (shouldPresent && state_ != State::Presented) {
        GravityWellHandoff handoff;
        if (activeEffect_) {
            handoff = activeEffect_->endForHandOff();
            activeEffect_.reset();
        }
        const auto lifetime = shared_from_this();
        if (delegate->presentForClickPresentationInteraction(*this, std::move(handoff))) {
            state_ = State::Presented;
        } else {
            state_ = State::Possible;
        }
        return;
    }
    if (event == ClickInteractionDriverEvent::Ended) {
        endHighlightEffect(true);
        if (state_ != State::Presented) {
            state_ = State::Possible;
        }
        delegate->clickPresentationInteractionEnded(*this);
    }
}

} // namespace uiui::detail::contextMenu
