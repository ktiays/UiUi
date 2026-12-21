//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Traits/TraitCollection.h"

namespace uiui {

enum class CellDragState { None, Lifting, Dragging };

enum class CellDropState { None, NotTargeted, Targeted };

struct CellConfigurationState {
    TraitCollection traitCollection;
    bool isDisabled = false;
    bool isHighlighted = false;
    bool isSelected = false;
    bool isFocused = false;
    bool isEditing = false;
    bool isExpanded = false;
    bool isSwiped = false;
    bool isReordering = false;
    CellDragState cellDragState = CellDragState::None;
    CellDropState cellDropState = CellDropState::None;

    bool operator==(const CellConfigurationState &) const = default;
};

} // namespace uiui
