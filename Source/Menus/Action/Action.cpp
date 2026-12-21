//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Menus/Action/Action.h"
#include "UiUi/Menus/Menu/Menu.h"
#include "UiUi/Events/Responder.h"
#include <algorithm>

namespace uiui {
Action::Action(std::string title, std::shared_ptr<const Image> image, std::string identifier, Handler handler)
    : MenuElement(std::move(title), std::move(image)), identifier_(std::move(identifier)),
      handler_(std::move(handler)) {}

Action::~Action() = default;

std::shared_ptr<Action> Action::create(
    std::string title, std::shared_ptr<const Image> image, std::string identifier, Handler handler
) {
    return std::shared_ptr<Action>(
        new Action(std::move(title), std::move(image), std::move(identifier), std::move(handler))
    );
}

void Action::setState(MenuElementState state) {
    setState(state, true);
}

void Action::setState(MenuElementState state, bool notifyingObservers) {
    state_ = state;
    if (!notifyingObservers) {
        return;
    }
    // Observers may change other leaves; iterate over a snapshot.
    const auto observers = stateObservers_;
    for (const auto &observer : observers) {
        if (auto menu = observer.lock()) {
            menu->elementStateDidChange(*this);
        }
    }
}

void Action::addStateObserver(const std::shared_ptr<Menu> &menu) {
    std::erase_if(stateObservers_, [](const auto &observer) { return observer.expired(); });
    const bool observed =
        std::any_of(stateObservers_.begin(), stateObservers_.end(), [&](const auto &observer) {
            return observer.lock() == menu;
        });
    if (!observed) {
        stateObservers_.push_back(menu);
    }
}

void Action::performWithSender(const std::shared_ptr<Responder> &sender) {
    const auto observers = stateObservers_;
    for (const auto &observer : observers) {
        if (auto menu = observer.lock()) {
            menu->elementWillPerformAction(*this);
        }
    }
    if (!handler_) {
        return;
    }
    const auto self = std::static_pointer_cast<Action>(shared_from_this());
    const auto handler = handler_;
    sender_ = sender;
    handler(*self);
    sender_.reset();
}

bool Action::isVisible() const {
    return !contains(attributes_, MenuElementAttributes::Hidden);
}

bool Action::canBeHighlighted() const {
    return !contains(attributes_, MenuElementAttributes::Disabled);
}

std::shared_ptr<MenuElement> Action::copy() const {
    auto result = create(title(), image(), identifier_, handler_);
    result->setSubtitle(subtitle());
    result->selectedImage_ = selectedImage_;
    result->discoverabilityTitle_ = discoverabilityTitle_;
    result->attributes_ = attributes_;
    result->state_ = state_;
    return result;
}
} // namespace uiui
