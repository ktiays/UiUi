//
//  ResourceLocation.cpp
//  Windows platform resources: files beside the executable, and the optional archive compiled into
//  the library by cmake/Windows.cmake.
//

#include "Source/Resources/Internal/ResourceLocation.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <string_view>
#include <vector>

namespace uiui::detail {
#if defined(UIUI_WINDOWS_SYSTEM_RESOURCES)
std::span<const uint8_t> windowsSystemResourceArchive();
#endif

namespace {
std::optional<std::filesystem::path> executablePath() {
    std::vector<wchar_t> buffer(MAX_PATH);
    for (;;) {
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0) {
            return std::nullopt;
        }
        if (length < buffer.size()) {
            return std::filesystem::path(std::wstring_view(buffer.data(), length));
        }
        buffer.resize(buffer.size() * 2);
    }
}
} // namespace

std::optional<std::filesystem::path> mainResourceDirectory() {
    return std::nullopt;
}

std::optional<std::filesystem::path> executableDirectory() {
    const auto path = executablePath();
    if (!path) {
        return std::nullopt;
    }
    return path->parent_path();
}

std::span<const uint8_t> platformEmbeddedResource(std::string_view name) {
#if defined(UIUI_WINDOWS_SYSTEM_RESOURCES)
    if (name == "UiUi.resources") {
        return windowsSystemResourceArchive();
    }
#else
    (void)name;
#endif
    return {};
}

} // namespace uiui::detail
