//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Menus/MenuElement/MenuElement.h"
#include <functional>

namespace uiui {
class Action;
class BarButtonItem;

enum class MenuOptions : uint32_t {
    None = 0,
    // Children appear in the parent menu, separated from their siblings.
    DisplayInline = 1 << 0,
    Destructive = 1 << 1,
    // Performing a leaf turns it on and every other leaf of the menu off.
    SingleSelection = 1 << 5,
    // An inline menu whose children appear as one row of images.
    DisplayAsPalette = 1 << 7,
};

constexpr MenuOptions operator|(MenuOptions a, MenuOptions b) {
    return static_cast<MenuOptions>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}

constexpr MenuOptions operator&(MenuOptions a, MenuOptions b) {
    return static_cast<MenuOptions>(static_cast<uint32_t>(a) & static_cast<uint32_t>(b));
}

constexpr bool contains(MenuOptions value, MenuOptions flag) {
    return (value & flag) == flag && flag != MenuOptions::None;
}

// An immutable group of elements, the counterpart of UIMenu. Replace a menu to change its children.
class Menu final : public MenuElement {
    public:
    static std::shared_ptr<Menu> create(
        std::string title,
        std::shared_ptr<const Image> image,
        std::string identifier,
        MenuOptions options,
        std::vector<std::shared_ptr<MenuElement>> children
    );

    static std::shared_ptr<Menu>
    create(std::string title, std::vector<std::shared_ptr<MenuElement>> children) {
        return create(std::move(title), nullptr, {}, MenuOptions::None, std::move(children));
    }

    static std::shared_ptr<Menu> create(std::vector<std::shared_ptr<MenuElement>> children) {
        return create({}, nullptr, {}, MenuOptions::None, std::move(children));
    }

    ~Menu() override;

    // A generated unique identifier when none was supplied.
    const std::string &identifier() const {
        return identifier_;
    }

    MenuOptions options() const {
        return options_;
    }

    bool displaysInline() const {
        return contains(options_, MenuOptions::DisplayInline);
    }

    const std::vector<std::shared_ptr<MenuElement>> &children() const {
        return children_;
    }

    MenuElementSize preferredElementSize() const {
        return preferredElementSize_;
    }

    void setPreferredElementSize(MenuElementSize size) {
        preferredElementSize_ = size;
    }

    // UIMenuDisplayPreferences.maximumNumberOfTitleLines: how many lines an element's title may
    // use, 0 for the system's three.
    size_t maximumNumberOfTitleLines() const {
        return maximumNumberOfTitleLines_;
    }

    void setMaximumNumberOfTitleLines(size_t lines) {
        maximumNumberOfTitleLines_ = lines;
    }

    // The selection indicator a submenu row shows beside its title.
    MenuElementState state() const {
        return state_;
    }

    void setState(MenuElementState state) {
        state_ = state;
    }

    // The leaves turned on, in depth-first order, including those of nested menus.
    std::vector<std::shared_ptr<MenuElement>> selectedElements() const;

    // A copy with the same identifier, options and metadata but different children.
    std::shared_ptr<Menu> menuByReplacingChildren(std::vector<std::shared_ptr<MenuElement>> children) const;

    bool isLeaf() const override {
        return false;
    }

    bool isVisible() const override;

    bool canBeHighlighted() const override {
        return true;
    }

    std::shared_ptr<MenuElement> copy() const override;

    private:
    friend class Action;
    friend class BarButtonItem;
    Menu(std::string title, std::shared_ptr<const Image> image);

    void observeChildren();

    void elementWillPerformAction(Action &action);

    void elementStateDidChange(Action &action);

    // The direct child that contains the leaf, or the leaf itself.
    std::shared_ptr<MenuElement> childElementForElement(const MenuElement &element) const;

    std::shared_ptr<Action> establishInitialDefaultSingleSelection();

    std::shared_ptr<Action> selectDefaultForcedSelection(bool notifying);

    // Keeps exactly one leaf selected; the bar button item mirrors that leaf.
    void
    setForcesAutomaticSelection(bool forced, std::function<void(const std::shared_ptr<Action> &)> delegate);

    std::string identifier_;
    MenuOptions options_ = MenuOptions::None;
    std::vector<std::shared_ptr<MenuElement>> children_;
    MenuElementState state_ = MenuElementState::Off;
    MenuElementSize preferredElementSize_ = MenuElementSize::Automatic;
    size_t maximumNumberOfTitleLines_ = 0;
    bool forcesAutomaticSelection_ = false;
    bool updatingSelection_ = false;
    std::function<void(const std::shared_ptr<Action> &)> forcedSelectionDelegate_;
};
} // namespace uiui
