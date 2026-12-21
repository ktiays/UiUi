//
//  Created by ktiays on 2026/11/18.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Resources/Internal/ResourceLocation.h"
#include <unistd.h>
#include <array>

// Android applications embed their pruned `UiUi.resources` archive directly into static storage,
// avoiding APK asset decompression and runtime copies, while standalone native test binaries can
// also discover files placed beside `/proc/self/exe`.
namespace uiui::detail {

#if defined(UIUI_ANDROID_SYSTEM_RESOURCES)
std::span<const uint8_t> androidSystemResourceArchive();
#endif

std::optional<std::filesystem::path> mainResourceDirectory() {
    return std::nullopt;
}

std::optional<std::filesystem::path> executableDirectory() {
    std::array<char, 4096> buffer{};
    const ssize_t length = readlink("/proc/self/exe", buffer.data(), buffer.size() - 1);
    if (length <= 0) {
        return std::nullopt;
    }
    buffer[static_cast<size_t>(length)] = '\0';
    return std::filesystem::path(buffer.data()).parent_path();
}

std::span<const uint8_t> platformEmbeddedResource(std::string_view name) {
#if defined(UIUI_ANDROID_SYSTEM_RESOURCES)
    if (name == "UiUi.resources") {
        return androidSystemResourceArchive();
    }
#else
    (void)name;
#endif
    return {};
}

} // namespace uiui::detail
