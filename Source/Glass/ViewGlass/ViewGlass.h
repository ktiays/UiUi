//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Source/Glass/GlassMaterialProvider/GlassMaterialProvider.h"
#include "UiUi/Interactions/FlexInteraction/FlexInteraction.h"

namespace uiui::detail::glass {
struct ViewGlass {
    GlassVariant variant = GlassVariant::Regular;
    bool flexible = false;
    FlexVariant flexVariant = FlexVariant::Automatic;
    bool allowsGrouping = true;

    ResolvedGlass resolve(ipr::Size size, UserInterfaceStyle userInterfaceStyle, double displayScale) const {
        return GlassMaterialProvider::resolve(
            {variant, size, userInterfaceStyle, std::nullopt, displayScale}
        );
    }

    static ViewGlass contextMenu() {
        return {GlassVariant::Regular, true, FlexVariant::Menu, false};
    }
};
} // namespace uiui::detail::glass
