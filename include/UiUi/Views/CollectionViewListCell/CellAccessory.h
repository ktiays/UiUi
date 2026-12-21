//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Colors/Color.h"
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace uiui {
class View;
class Menu;

// When a cell shows an accessory, as UICellAccessory.DisplayedState.
enum class CellAccessoryDisplayedState { Always, WhenEditing, WhenNotEditing };

// Which side of a custom view accessory it sits on, as UICellAccessory.Placement.
enum class CellAccessoryPlacement { Leading, Trailing };

// An accessory of a list cell, as UICellAccessory: a system control or a custom view beside the
// cell's content. Standard accessories take a slot 24 points wide (scaled with Dynamic Type) unless
// a reserved width is given; the disclosure indicator's slot is its image's size.
class CellAccessory {
    public:
    enum class Kind {
        DisclosureIndicator,
        Checkmark,
        Detail,
        Delete,
        Insert,
        Reorder,
        Multiselect,
        OutlineDisclosure,
        Label,
        CustomView,
        PopUpMenu
    };

    using Action = std::function<void()>;

    static CellAccessory
    disclosureIndicator(CellAccessoryDisplayedState state = CellAccessoryDisplayedState::Always);

    static CellAccessory checkmark(CellAccessoryDisplayedState state = CellAccessoryDisplayedState::Always);

    static CellAccessory detail(
        Action action = {}, CellAccessoryDisplayedState state = CellAccessoryDisplayedState::WhenNotEditing
    );

    // UICellAccessory.delete: a red removal control, shown while editing.
    static CellAccessory deletion(
        Action action = {}, CellAccessoryDisplayedState state = CellAccessoryDisplayedState::WhenEditing
    );

    // UICellAccessory.insert.
    static CellAccessory insertion(
        Action action = {}, CellAccessoryDisplayedState state = CellAccessoryDisplayedState::WhenEditing
    );

    static CellAccessory
    reorder(CellAccessoryDisplayedState state = CellAccessoryDisplayedState::WhenEditing);

    static CellAccessory
    multiselect(CellAccessoryDisplayedState state = CellAccessoryDisplayedState::WhenEditing);

    // A chevron that points down while its item is expanded; the action toggles the expansion.
    static CellAccessory outlineDisclosure(
        Action action = {}, CellAccessoryDisplayedState state = CellAccessoryDisplayedState::Always
    );

    static CellAccessory
    label(std::string text, CellAccessoryDisplayedState state = CellAccessoryDisplayedState::Always);

    static CellAccessory customView(
        std::shared_ptr<View> view,
        CellAccessoryPlacement placement,
        CellAccessoryDisplayedState state = CellAccessoryDisplayedState::Always
    );

    static CellAccessory popUpMenu(
        std::shared_ptr<Menu> menu, CellAccessoryDisplayedState state = CellAccessoryDisplayedState::Always
    );

    Kind kind() const {
        return kind_;
    }

    CellAccessoryDisplayedState displayedState = CellAccessoryDisplayedState::Always;
    bool isHidden = false;
    // The slot width; unset uses the standard width.
    std::optional<double> reservedLayoutWidth;
    std::optional<Color> tintColor;
    Action action;
    std::string text;
    std::shared_ptr<View> view;
    std::shared_ptr<Menu> menu;
    CellAccessoryPlacement placement = CellAccessoryPlacement::Trailing;

    // Whether it shows with the cell in that editing state.
    bool isDisplayed(bool editing) const;

    private:
    explicit CellAccessory(Kind kind) : kind_(kind) {}

    Kind kind_;
};
} // namespace uiui
