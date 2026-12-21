//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Resources/ResourceBundle.h"
#include "Source/Resources/Internal/BuiltInResources.h"
#include "Source/Resources/Internal/ResourceBundleAccess.h"
#include "Source/Resources/Internal/ResourceLocation.h"
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <unordered_map>

namespace uiui {
namespace {
constexpr const char *systemResourcesName = "UiUi.resources";
constexpr std::streamoff maximumArchiveSize = 256 * 1024 * 1024;

struct SystemResources {
    std::mutex mutex;
    bool resolved = false;
    std::optional<std::filesystem::path> path;
    std::shared_ptr<const ResourceBundle> bundle;
};

SystemResources &systemResources() {
    static SystemResources resources;
    return resources;
}

struct EmbeddedResources {
    std::mutex mutex;
    std::unordered_map<std::string, std::span<const uint8_t>> archives;
};

EmbeddedResources &embeddedResources() {
    static EmbeddedResources resources;
    return resources;
}

std::optional<std::span<const uint8_t>> lookupEmbeddedResource(std::string_view name) {
    {
        auto &registry = embeddedResources();
        std::lock_guard lock(registry.mutex);
        if (const auto found = registry.archives.find(std::string(name)); found != registry.archives.end()) {
            return found->second;
        }
    }
    if (const auto archive = detail::platformEmbeddedResource(name); !archive.empty()) {
        return archive;
    }
    return std::nullopt;
}

// An explicit path or UIUI_RESOURCES_PATH is authoritative; otherwise the application's
// resource directory, then the executable's directory.
std::shared_ptr<const ResourceBundle>
locateSystemResources(const std::optional<std::filesystem::path> &path) {
    if (path) {
        return ResourceBundle::fromFile(*path);
    }
    if (const char *environment = std::getenv("UIUI_RESOURCES_PATH"); environment && *environment) {
        return ResourceBundle::fromFile(environment);
    }
    return ResourceBundle::fromResourceNamed(systemResourcesName);
}
} // namespace

namespace detail {
void registerEmbeddedResource(std::string_view name, std::span<const uint8_t> data) {
    auto &registry = embeddedResources();
    std::lock_guard lock(registry.mutex);
    if (data.empty()) {
        registry.archives.erase(std::string(name));
    } else {
        registry.archives[std::string(name)] = data;
    }
}
} // namespace detail

ResourceBundle::ResourceBundle(std::shared_ptr<const detail::ResourceArchive> archive)
    : archive_(std::move(archive)), caches_(std::make_unique<detail::ResourceBundleCaches>()) {
    caches_->images.resize(archive_->entryCount());
}

ResourceBundle::~ResourceBundle() = default;

const ResourceBundle &ResourceBundle::builtIn() {
    static const std::shared_ptr<const ResourceBundle> bundle = [] {
        auto archive = detail::ResourceArchive::fromStaticData(detail::builtInResourceArchive());
        if (!archive) {
            throw std::logic_error("The built-in resource archive is invalid");
        }
        return std::shared_ptr<const ResourceBundle>(new ResourceBundle(std::move(archive)));
    }();
    return *bundle;
}

std::shared_ptr<const ResourceBundle> ResourceBundle::system() {
    auto &resources = systemResources();
    std::lock_guard lock(resources.mutex);
    if (!resources.resolved) {
        resources.bundle = locateSystemResources(resources.path);
        resources.resolved = true;
    }
    return resources.bundle;
}

void ResourceBundle::setSystemResourcesPath(std::optional<std::filesystem::path> path) {
    auto &resources = systemResources();
    std::lock_guard lock(resources.mutex);
    resources.path = std::move(path);
    resources.resolved = false;
    resources.bundle.reset();
}

std::shared_ptr<const ResourceBundle> ResourceBundle::fromResourceNamed(const std::filesystem::path &name) {
    if (name.empty()) {
        return nullptr;
    }
    if (const auto embedded = lookupEmbeddedResource(name.generic_string())) {
        auto archive = detail::ResourceArchive::fromStaticData(*embedded);
        return archive ? std::shared_ptr<const ResourceBundle>(new ResourceBundle(std::move(archive)))
                       : nullptr;
    }
    for (const auto &directory : {detail::mainResourceDirectory(), detail::executableDirectory()}) {
        if (directory) {
            if (auto bundle = fromFile(*directory / name)) {
                return bundle;
            }
        }
    }
    return nullptr;
}

std::shared_ptr<const ResourceBundle> ResourceBundle::fromFile(const std::filesystem::path &path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        return nullptr;
    }
    const auto size = static_cast<std::streamoff>(file.tellg());
    if (size <= 0 || size > maximumArchiveSize) {
        return nullptr;
    }
    std::vector<uint8_t> data(static_cast<size_t>(size));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char *>(data.data()), size)) {
        return nullptr;
    }
    return fromData(std::move(data));
}

std::shared_ptr<const ResourceBundle> ResourceBundle::fromData(std::vector<uint8_t> data) {
    auto archive = detail::ResourceArchive::fromData(std::move(data));
    return archive ? std::shared_ptr<const ResourceBundle>(new ResourceBundle(std::move(archive))) : nullptr;
}
} // namespace uiui
