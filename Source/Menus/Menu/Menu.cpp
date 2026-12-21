//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Menus/Menu/Menu.h"
#include "UiUi/Menus/Action/Action.h"
#include <atomic>

namespace uiui {
namespace {
// Visits the actions of a subtree in depth-first order; deferred elements are not visited,
// as in UIMenu's selection visitors. The visitor returns false to stop.
bool visitActions(
    const std::vector<std::shared_ptr<MenuElement>> &children, const std::function<bool(Action &)> &visitor
) {
    for (const auto &child : children) {
        if (auto action = std::dynamic_pointer_cast<Action>(child)) {
            if (!visitor(*action)) {
                return false;
            }
        } else if (auto menu = std::dynamic_pointer_cast<Menu>(child)) {
            if (!visitActions(menu->children(), visitor)) {
                return false;
            }
        }
    }
    return true;
}

bool containsElement(const MenuElement &container, const MenuElement &element) {
    if (&container == &element) {
        return true;
    }
    if (const auto *menu = dynamic_cast<const Menu *>(&container)) {
        for (const auto &child : menu->children()) {
            if (containsElement(*child, element)) {
                return true;
            }
        }
    }
    return false;
}
} // namespace

Menu::Menu(std::string title, std::shared_ptr<const Image> image)
    : MenuElement(std::move(title), std::move(image)) {}

Menu::~Menu() = default;

std::shared_ptr<Menu> Menu::create(
    std::string title,
    std::shared_ptr<const Image> image,
    std::string identifier,
    MenuOptions options,
    std::vector<std::shared_ptr<MenuElement>> children
) {
    auto result = std::shared_ptr<Menu>(new Menu(std::move(title), std::move(image)));
    if (identifier.empty()) {
        static std::atomic<uint64_t> counter{0};
        identifier = "uiui.menu.dynamic." + std::to_string(++counter);
    }
    result->identifier_ = std::move(identifier);
    result->options_ = options;
    std::erase(children, nullptr);
    result->children_ = std::move(children);
    if (contains(options, MenuOptions::SingleSelection)) {
        result->observeChildren();
        result->establishInitialDefaultSingleSelection();
    }
    return result;
}

void Menu::observeChildren() {
    const auto self = std::static_pointer_cast<Menu>(shared_from_this());
    visitActions(children_, [&](Action &action) {
        action.addStateObserver(self);
        return true;
    });
}

std::vector<std::shared_ptr<MenuElement>> Menu::selectedElements() const {
    std::vector<std::shared_ptr<MenuElement>> result;
    visitActions(children_, [&](Action &action) {
        if (action.state() == MenuElementState::On) {
            result.push_back(action.shared_from_this());
        }
        return true;
    });
    return result;
}

bool Menu::isVisible() const {
    for (const auto &child : children_) {
        if (child->isVisible()) {
            return true;
        }
    }
    return false;
}

std::shared_ptr<Menu>
Menu::menuByReplacingChildren(std::vector<std::shared_ptr<MenuElement>> children) const {
    auto result = create(title(), image(), identifier_, options_, std::move(children));
    result->setSubtitle(subtitle());
    result->state_ = state_;
    result->preferredElementSize_ = preferredElementSize_;
    result->maximumNumberOfTitleLines_ = maximumNumberOfTitleLines_;
    return result;
}

std::shared_ptr<MenuElement> Menu::copy() const {
    std::vector<std::shared_ptr<MenuElement>> children;
    children.reserve(children_.size());
    for (const auto &child : children_) {
        children.push_back(child->copy());
    }
    return menuByReplacingChildren(std::move(children));
}

std::shared_ptr<MenuElement> Menu::childElementForElement(const MenuElement &element) const {
    for (const auto &child : children_) {
        if (containsElement(*child, element)) {
            return child;
        }
    }
    return nullptr;
}

void Menu::elementWillPerformAction(Action &action) {
    if (action.state() != MenuElementState::On) {
        action.setState(MenuElementState::On, true);
    }
}

void Menu::elementStateDidChange(Action &action) {
    if ((!contains(options_, MenuOptions::SingleSelection) && !forcesAutomaticSelection_) ||
        updatingSelection_) {
        return;
    }
    updatingSelection_ = true;
    std::shared_ptr<Action> selected;
    if (action.state() == MenuElementState::On) {
        selected = std::static_pointer_cast<Action>(action.shared_from_this());
        visitActions(children_, [&](Action &other) {
            if (&other != &action && other.state() == MenuElementState::On) {
                other.setState(MenuElementState::Off, false);
            }
            return true;
        });
    }
    if (forcesAutomaticSelection_) {
        if (!selected) {
            // A forced selection never becomes empty; the default leaf takes over.
            const auto current = selectedElements();
            selected = current.empty() ? selectDefaultForcedSelection(false)
                                       : std::static_pointer_cast<Action>(current.front());
        }
        if (forcedSelectionDelegate_) {
            forcedSelectionDelegate_(selected);
        }
    }
    updatingSelection_ = false;
}

std::shared_ptr<Action> Menu::establishInitialDefaultSingleSelection() {
    // Keeps the first selected leaf in depth-first order, turns any later selected leaves off without
    // notifying observers, and falls back to the first visible enabled leaf when automatic selection is
    // forced.
    std::shared_ptr<Action> selected;
    visitActions(children_, [&](Action &action) {
        if (action.state() == MenuElementState::On) {
            if (!selected) {
                selected = std::static_pointer_cast<Action>(action.shared_from_this());
            } else {
                action.setState(MenuElementState::Off, false);
            }
        }
        return true;
    });
    if (forcesAutomaticSelection_ && !selected) {
        selected = selectDefaultForcedSelection(false);
    }
    return selected;
}

std::shared_ptr<Action> Menu::selectDefaultForcedSelection(bool notifying) {
    std::shared_ptr<Action> result;
    visitActions(children_, [&](Action &action) {
        if (action.isVisible() && action.canBeHighlighted()) {
            result = std::static_pointer_cast<Action>(action.shared_from_this());
            return false;
        }
        return true;
    });
    if (result) {
        result->setState(MenuElementState::On, notifying);
    }
    return result;
}

void Menu::setForcesAutomaticSelection(
    bool forced, std::function<void(const std::shared_ptr<Action> &)> delegate
) {
    forcesAutomaticSelection_ = forced;
    forcedSelectionDelegate_ = forced ? std::move(delegate) : nullptr;
    if (!forced) {
        return;
    }
    observeChildren();
    const auto selected = establishInitialDefaultSingleSelection();
    if (forcedSelectionDelegate_) {
        forcedSelectionDelegate_(selected);
    }
}
} // namespace uiui
