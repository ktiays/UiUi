//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string_view>

namespace uiui::detail {
// The application's resource directory: an app bundle's Resources directory, or the directory
// of a plain executable.
std::optional<std::filesystem::path> mainResourceDirectory();

std::optional<std::filesystem::path> executableDirectory();

// An archive compiled into the library for this platform under its resource name (such as
// UiUi.resources in the browser build), in static storage.
std::span<const uint8_t> platformEmbeddedResource(std::string_view name);

// Registers an archive compiled into static storage under its resource name so
// ResourceBundle::fromResourceNamed resolves it directly without copying or reading a file
// system. Passing an empty span removes a registration.
void registerEmbeddedResource(std::string_view name, std::span<const uint8_t> data);
} // namespace uiui::detail
