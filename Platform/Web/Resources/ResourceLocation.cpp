//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Resources/Internal/ResourceLocation.h"

// A browser application compiles its resource archives into static storage so they are read
// directly from WebAssembly memory without an emulated file system or runtime copy.
namespace uiui::detail {
#if defined(UIUI_WEB_SYSTEM_RESOURCES)
std::span<const uint8_t> webSystemResourceArchive();
#endif

std::optional<std::filesystem::path> mainResourceDirectory() {
    return std::nullopt;
}

std::optional<std::filesystem::path> executableDirectory() {
    return std::nullopt;
}

std::span<const uint8_t> platformEmbeddedResource(std::string_view name) {
#if defined(UIUI_WEB_SYSTEM_RESOURCES)
    if (name == "UiUi.resources") {
        return webSystemResourceArchive();
    }
#else
    (void)name;
#endif
    return {};
}
} // namespace uiui::detail
