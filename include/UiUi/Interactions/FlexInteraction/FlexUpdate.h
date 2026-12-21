//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "Scene/Layer.h"

namespace uiui {
struct FlexUpdate {
    ipr::Point scale{1, 1};
    ipr::Point translation;
    bool active = false;
};
} // namespace uiui
