//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

namespace uiui {
namespace detail {
class ResourceArchive;
struct ResourceBundleAccess;
struct ResourceBundleCaches;
} // namespace detail

// An immutable set of named images and symbols, read from a UiUi resource archive (built by
// script/resources/build_resources.py). Look resources up with Image::named.
class ResourceBundle : public std::enable_shared_from_this<ResourceBundle> {
    public:
    // Resources compiled into the library; always available.
    static const ResourceBundle &builtIn();
    // UiUi.resources, shipped beside the application and excluded by building with
    // UIUI_BUILD_SYSTEM_RESOURCES=OFF. Null when it is excluded, missing or invalid.
    static std::shared_ptr<const ResourceBundle> system();
    // Replaces the system resources' location; nullopt restores the default lookup. Images
    // already created keep their resources.
    static void setSystemResourcesPath(std::optional<std::filesystem::path> path);
    // Searches the application's resource directory, then the executable's directory, for an
    // archive file with the given name. Null when it is missing or invalid.
    static std::shared_ptr<const ResourceBundle> fromResourceNamed(const std::filesystem::path &name);
    // Null when the file is missing or is not a valid archive.
    static std::shared_ptr<const ResourceBundle> fromFile(const std::filesystem::path &path);
    static std::shared_ptr<const ResourceBundle> fromData(std::vector<uint8_t> data);

    ResourceBundle(const ResourceBundle &) = delete;
    ResourceBundle &operator=(const ResourceBundle &) = delete;
    ~ResourceBundle();

    private:
    friend struct detail::ResourceBundleAccess;
    explicit ResourceBundle(std::shared_ptr<const detail::ResourceArchive> archive);

    std::shared_ptr<const detail::ResourceArchive> archive_;
    std::unique_ptr<detail::ResourceBundleCaches> caches_;
};
} // namespace uiui
