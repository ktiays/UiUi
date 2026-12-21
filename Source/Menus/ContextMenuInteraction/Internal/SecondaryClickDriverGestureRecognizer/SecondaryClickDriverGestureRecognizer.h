//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Source/Menus/ContextMenuInteraction/Internal/ContextualMenuGestureRecognizer/ContextualMenuGestureRecognizer.h"

namespace uiui::detail::contextMenu {

class SecondaryClickDriverGestureRecognizer final : public ContextualMenuGestureRecognizer {
    public:
    SecondaryClickDriverGestureRecognizer();
};

} // namespace uiui::detail::contextMenu
