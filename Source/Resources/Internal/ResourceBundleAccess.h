//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Resources/ResourceBundle.h"
#include "Source/Resources/Internal/ResourceArchive.h"
#include <compare>
#include <map>
#include <mutex>
#include <string>

namespace uiui {
class Image;
} // namespace uiui

namespace uiui::detail {
struct SymbolImageKey {
    std::string name;
    double pointSize;
    int weight;
    int sizeClass;
    double displayScale;
    bool tinted;
    float red;
    float green;
    float blue;
    float alpha;

    auto operator<=>(const SymbolImageKey &) const = default;
};

// Weak references to the bundle's live images, so simultaneous users share decoded pixels and
// unused images are released.
struct ResourceBundleCaches {
    std::mutex mutex;
    std::vector<std::weak_ptr<const Image>> images;
    std::map<SymbolImageKey, std::vector<std::weak_ptr<const Image>>> symbols;
    size_t symbolPruneThreshold = 64;
};

struct ResourceBundleAccess {
    static const ResourceArchive &archive(const ResourceBundle &bundle) {
        return *bundle.archive_;
    }

    static ResourceBundleCaches &caches(const ResourceBundle &bundle) {
        return *bundle.caches_;
    }
};
} // namespace uiui::detail
