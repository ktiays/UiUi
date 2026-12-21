//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Images/Image.h"
#include "UiUi/Resources/ResourceBundle.h"
#include <optional>
#include <string>

namespace uiui::detail {
// What a symbol image was resolved from, so it can be resolved again with another
// configuration or tint.
struct SymbolImageDescription {
    std::shared_ptr<const ResourceBundle> bundle;
    std::string name;
    ImageSymbolConfiguration configuration;
    std::optional<ipr::Color> tint;

    // Null when `name` is not a symbol in `bundle`, the configuration is invalid or the
    // platform cannot rasterize vector glyphs. Live images are shared through the bundle.
    static std::shared_ptr<const Image> image(
        std::shared_ptr<const ResourceBundle> bundle,
        std::string_view name,
        const ImageSymbolConfiguration &configuration,
        std::optional<ipr::Color> tint
    );
};
} // namespace uiui::detail
