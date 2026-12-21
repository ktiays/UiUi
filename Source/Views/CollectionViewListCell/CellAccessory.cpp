//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/CollectionViewListCell/CellAccessory.h"

namespace uiui {
namespace {
CellAccessory configured(CellAccessory accessory, CellAccessoryDisplayedState state) {
    accessory.displayedState = state;
    return accessory;
}
} // namespace

CellAccessory CellAccessory::disclosureIndicator(CellAccessoryDisplayedState state) {
    return configured(CellAccessory(Kind::DisclosureIndicator), state);
}

CellAccessory CellAccessory::checkmark(CellAccessoryDisplayedState state) {
    return configured(CellAccessory(Kind::Checkmark), state);
}

CellAccessory CellAccessory::detail(Action action, CellAccessoryDisplayedState state) {
    auto accessory = configured(CellAccessory(Kind::Detail), state);
    accessory.action = std::move(action);
    return accessory;
}

CellAccessory CellAccessory::deletion(Action action, CellAccessoryDisplayedState state) {
    auto accessory = configured(CellAccessory(Kind::Delete), state);
    accessory.action = std::move(action);
    accessory.placement = CellAccessoryPlacement::Leading;
    return accessory;
}

CellAccessory CellAccessory::insertion(Action action, CellAccessoryDisplayedState state) {
    auto accessory = configured(CellAccessory(Kind::Insert), state);
    accessory.action = std::move(action);
    accessory.placement = CellAccessoryPlacement::Leading;
    return accessory;
}

CellAccessory CellAccessory::reorder(CellAccessoryDisplayedState state) {
    return configured(CellAccessory(Kind::Reorder), state);
}

CellAccessory CellAccessory::multiselect(CellAccessoryDisplayedState state) {
    auto accessory = configured(CellAccessory(Kind::Multiselect), state);
    accessory.placement = CellAccessoryPlacement::Leading;
    return accessory;
}

CellAccessory CellAccessory::outlineDisclosure(Action action, CellAccessoryDisplayedState state) {
    auto accessory = configured(CellAccessory(Kind::OutlineDisclosure), state);
    accessory.action = std::move(action);
    return accessory;
}

CellAccessory CellAccessory::label(std::string text, CellAccessoryDisplayedState state) {
    auto accessory = configured(CellAccessory(Kind::Label), state);
    accessory.text = std::move(text);
    return accessory;
}

CellAccessory CellAccessory::customView(
    std::shared_ptr<View> view, CellAccessoryPlacement placement, CellAccessoryDisplayedState state
) {
    auto accessory = configured(CellAccessory(Kind::CustomView), state);
    accessory.view = std::move(view);
    accessory.placement = placement;
    return accessory;
}

CellAccessory CellAccessory::popUpMenu(std::shared_ptr<Menu> menu, CellAccessoryDisplayedState state) {
    auto accessory = configured(CellAccessory(Kind::PopUpMenu), state);
    accessory.menu = std::move(menu);
    return accessory;
}

bool CellAccessory::isDisplayed(bool editing) const {
    if (isHidden) {
        return false;
    }
    switch (displayedState) {
        case CellAccessoryDisplayedState::Always:
            return true;
        case CellAccessoryDisplayedState::WhenEditing:
            return editing;
        case CellAccessoryDisplayedState::WhenNotEditing:
            return !editing;
    }
    return true;
}
} // namespace uiui
