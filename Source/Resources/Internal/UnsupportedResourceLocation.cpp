//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Resources/Internal/ResourceLocation.h"

namespace uiui::detail {
std::optional<std::filesystem::path> mainResourceDirectory() {
    return std::nullopt;
}

std::optional<std::filesystem::path> executableDirectory() {
    return std::nullopt;
}

std::span<const uint8_t> platformEmbeddedResource(std::string_view) {
    return {};
}
} // namespace uiui::detail
