//
//  Created by ktiays on 2026/12/5.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Menus/ContextualAction/ContextualAction.h"
#include <vector>

namespace uiui {
struct SwipeActionsConfiguration {
    std::vector<std::shared_ptr<ContextualAction>> actions;
    bool performsFirstActionWithFullSwipe = true;
};
} // namespace uiui
