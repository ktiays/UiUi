//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

namespace uiui {

// Process-wide behavioral adaptations. Defaults preserve UIKit interaction semantics.
class BehaviorSettings {
    public:
    // Hosts must opt in explicitly; the operating system never selects this setting.
    static bool isDesktopInteractionEnabled();

    // Changes are read on subsequent input events, including by existing controls.
    static void setDesktopInteractionEnabled(bool enabled);
};

} // namespace uiui
