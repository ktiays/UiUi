//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Configuration/BehaviorSettings/BehaviorSettings.h"
#include <atomic>

namespace uiui {
namespace {
std::atomic<bool> desktopInteractionEnabled{false};
}

bool BehaviorSettings::isDesktopInteractionEnabled() {
    return desktopInteractionEnabled.load(std::memory_order_relaxed);
}

void BehaviorSettings::setDesktopInteractionEnabled(bool enabled) {
    desktopInteractionEnabled.store(enabled, std::memory_order_relaxed);
}

} // namespace uiui
