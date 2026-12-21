//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Events/Event.h"
#include <algorithm>

namespace uiui::detail {

inline bool tapRecognizerTouchesBeganMeetButtonMask(
    const Touches &touches, const Event &event, EventButtonMask required, bool &hasPointerTouch
) {
    if (!hasPointerTouch) {
        hasPointerTouch = std::any_of(touches.begin(), touches.end(), [](const auto &touch) {
            return touch->isPointerTouch();
        });
    }
    if (!hasPointerTouch) {
        return true;
    }
    auto mask = static_cast<uint64_t>(event.buttonMask());
    if ((event.modifierFlags() & KeyModifierFlags::Control) != KeyModifierFlags::None) {
        mask = (mask & ~uint64_t(3)) | uint64_t(2);
    }
    return (mask & static_cast<uint64_t>(required)) != 0;
}

} // namespace uiui::detail
