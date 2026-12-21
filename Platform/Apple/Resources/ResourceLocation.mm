//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Resources/Internal/ResourceLocation.h"
#import <CoreFoundation/CoreFoundation.h>
#include <mach-o/dyld.h>
#include <climits>
#include <cstdint>
#include <system_error>
#include <vector>

namespace uiui::detail {
std::optional<std::filesystem::path> mainResourceDirectory() {
    CFBundleRef bundle = CFBundleGetMainBundle();
    if (!bundle) {
        return std::nullopt;
    }
    CFURLRef url = CFBundleCopyResourcesDirectoryURL(bundle);
    if (!url) {
        return std::nullopt;
    }
    CFURLRef absolute = CFURLCopyAbsoluteURL(url);
    CFRelease(url);
    char path[PATH_MAX];
    const bool converted =
        absolute &&
        CFURLGetFileSystemRepresentation(absolute, true, reinterpret_cast<UInt8 *>(path), sizeof(path));
    if (absolute) {
        CFRelease(absolute);
    }
    return converted ? std::optional<std::filesystem::path>(path) : std::nullopt;
}

std::optional<std::filesystem::path> executableDirectory() {
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::vector<char> buffer(size + 1);
    if (_NSGetExecutablePath(buffer.data(), &size) != 0) {
        return std::nullopt;
    }
    std::error_code error;
    const auto path = std::filesystem::weakly_canonical(buffer.data(), error);
    return error ? std::nullopt : std::optional<std::filesystem::path>(path.parent_path());
}

std::span<const uint8_t> platformEmbeddedResource(std::string_view) {
    return {};
}
} // namespace uiui::detail
