//
//  Created by ktiays on 2026/9/23.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/BarButtonItem/BarButtonItem.h"
#include <algorithm>

namespace uiui {
BarButtonItem::BarButtonItem(std::string title, Action action)
    : title_(std::move(title)), action_(std::move(action)) {}

void BarButtonItem::setTitle(std::string title) {
    title_ = std::move(title);

    invalidate();
}

void BarButtonItem::setIdentifier(std::string identifier) {
    identifier_ = std::move(identifier);
    invalidate();
}

void BarButtonItem::setEnabled(bool enabled) {
    enabled_ = enabled;
    invalidate();
}

void BarButtonItem::setImage(std::shared_ptr<const Image> image) {
    image_ = std::move(image);

    invalidate();
}

void BarButtonItem::setCustomView(std::shared_ptr<View> view) {
    customView_ = std::move(view);

    invalidate();
}

void BarButtonItem::setHidesSharedBackground(bool hidden) {
    if (hidesSharedBackground_ != hidden) {
        hidesSharedBackground_ = hidden;
        invalidate();
    }
}

void BarButtonItem::setSharesBackground(bool shares) {
    if (sharesBackground_ != shares) {
        sharesBackground_ = shares;
        invalidate();
    }
}

bool BarButtonItem::requiresOwnSection() const {
    return hidesSharedBackground_ || !sharesBackground_ || (!title_.empty() && !image_ && !customView_);
}

void BarButtonItem::setAction(Action action) {
    action_ = std::move(action);
    updateForAutomaticSelection();
    invalidate();
}

void BarButtonItem::performAction() {
    performActionWithSender(nullptr);
}

void BarButtonItem::performActionWithSender(const std::shared_ptr<Responder> &sender) {
    if (!enabled_) {
        return;
    }
    if (const auto primary = primaryAction_) {
        primary->performWithSender(sender);
    }
    if (const auto action = action_) {
        action();
    }
}

void BarButtonItem::setMenu(std::shared_ptr<Menu> menu) {
    if (menu_ == menu) {
        return;
    }
    if (menu_) {
        menu_->setForcesAutomaticSelection(false, {});
    }
    menu_ = menu ? std::static_pointer_cast<Menu>(menu->copy()) : nullptr;
    updateForAutomaticSelection();
    invalidate();
    std::erase_if(menuObservers_, [](const MenuObserver &entry) { return entry.owner.expired(); });
    const auto menuObservers = menuObservers_;
    const auto currentMenu = menu_;
    for (const auto &entry : menuObservers) {
        if (entry.owner.lock() && entry.handler) {
            entry.handler(currentMenu);
        }
    }
}

void BarButtonItem::setPrimaryAction(std::shared_ptr<uiui::Action> action) {
    primaryAction_ = action ? std::static_pointer_cast<uiui::Action>(action->copy()) : nullptr;
    if (primaryAction_) {
        if (!primaryAction_->title().empty()) {
            title_ = primaryAction_->title();
        }
        if (primaryAction_->image()) {
            image_ = primaryAction_->image();
        }
    }
    updateForAutomaticSelection();
    invalidate();
}

bool BarButtonItem::menuIsPrimary() const {
    return menu_ && !action_ && !primaryAction_;
}

void BarButtonItem::setChangesSelectionAsPrimaryAction(bool changes) {
    if (changesSelectionAsPrimaryAction_ != changes) {
        changesSelectionAsPrimaryAction_ = changes;
        updateForAutomaticSelection();
        invalidate();
    }
}

void BarButtonItem::updateForAutomaticSelection() {
    if (!menu_) {
        return;
    }
    if (!changesSelectionAsPrimaryAction_ || !menuIsPrimary()) {
        menu_->setForcesAutomaticSelection(false, {});
        return;
    }
    const auto weak = weak_from_this();
    menu_->setForcesAutomaticSelection(true, [weak](const std::shared_ptr<uiui::Action> &selected) {
        auto self = weak.lock();
        if (!self) {
            return;
        }
        self->title_ = selected ? selected->title() : std::string();
        self->image_ = selected ? selected->image() : nullptr;
        self->invalidate();
    });
}

void BarButtonItem::observe(const std::shared_ptr<View> &view) {
    std::erase_if(observers_, [](const auto &entry) { return entry.expired(); });

    if (std::none_of(observers_.begin(), observers_.end(), [&](const auto &entry) {
            return entry.lock() == view;
        })) {
        observers_.push_back(view);
    }
}

void BarButtonItem::observeMenu(
    const std::shared_ptr<View> &owner,
    std::function<void(const std::shared_ptr<Menu> &)> handler
) {
    std::erase_if(menuObservers_, [](const MenuObserver &entry) { return entry.owner.expired(); });
    for (auto &entry : menuObservers_) {
        if (entry.owner.lock() == owner) {
            entry.handler = std::move(handler);
            return;
        }
    }
    menuObservers_.push_back({owner, std::move(handler)});
}

void BarButtonItem::invalidate() {
    for (const auto &entry : observers_) {
        if (auto view = entry.lock()) {
            view->setNeedsLayout();
        }
    }
}
} // namespace uiui
