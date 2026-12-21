//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Images/Internal/SymbolImage.h"
#include "Source/Images/Internal/PathRasterizer.h"
#include "Source/Images/Internal/VectorGlyphImageSource.h"
#include "Source/Resources/Internal/ResourceBundleAccess.h"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace uiui::detail {
namespace {
constexpr double defaultPointSize = 17;
constexpr double defaultDisplayScale = 3;

int glyphWeight(ImageSymbolWeight weight) {
    // UltraLight through Black are 1 through 9; unspecified is Regular.
    return weight == ImageSymbolWeight::Unspecified ? static_cast<int>(ImageSymbolWeight::Regular)
                                                    : static_cast<int>(weight);
}

int glyphSizeClass(ImageSymbolScale scale) {
    switch (scale) {
        case ImageSymbolScale::Small:
            return 1;
        case ImageSymbolScale::Large:
            return 3;
        default:
            return 2;
    }
}
} // namespace

std::shared_ptr<const Image> SymbolImageDescription::image(
    std::shared_ptr<const ResourceBundle> bundle,
    std::string_view name,
    const ImageSymbolConfiguration &configuration,
    std::optional<ipr::Color> tint
) {
    const double pointSize = configuration.pointSize.value_or(defaultPointSize);
    const double displayScale = configuration.displayScale.value_or(defaultDisplayScale);
    if (!bundle || !canRasterizeVectorGlyphs() || !std::isfinite(pointSize) || !(pointSize > 0) ||
        !std::isfinite(displayScale) || !(displayScale > 0)) {
        return nullptr;
    }
    const auto &archive = ResourceBundleAccess::archive(*bundle);
    if (!archive.containsVectorGlyph(name)) {
        return nullptr;
    }
    const int weight = glyphWeight(configuration.weight);
    const int sizeClass = glyphSizeClass(configuration.scale);
    const auto color = tint.value_or(ipr::Color{0, 0, 0, 1});
    const SymbolImageKey key{
        std::string(name),
        pointSize,
        weight,
        sizeClass,
        displayScale,
        tint.has_value(),
        color.red,
        color.green,
        color.blue,
        color.alpha
    };
    auto &caches = ResourceBundleAccess::caches(*bundle);
    std::lock_guard lock(caches.mutex);
    auto &variants = caches.symbols[key];
    std::erase_if(variants, [](const auto &variant) { return variant.expired(); });
    std::shared_ptr<const Image> equivalent;
    for (const auto &variant : variants) {
        if (auto existing = variant.lock()) {
            if (*existing->symbolConfiguration() == configuration) {
                return existing;
            }
            equivalent = std::move(existing);
        }
    }
    std::shared_ptr<Image> image;
    if (equivalent) {
        // Equal raster sizes can have different explicit size, weight or scale overrides.
        image.reset(new Image(equivalent->source(), displayScale));
        image->baselineOffset_ = equivalent->baselineOffset_;
    } else {
        const auto source = VectorGlyphImageSource::create(
            archive.vectorGlyph(name, {weight, sizeClass}), pointSize, displayScale, color
        );
        if (!source) {
            caches.symbols.erase(key);
            return nullptr;
        }
        image.reset(new Image(source, displayScale));
        image->baselineOffset_ = source->baselinePixels() / displayScale;
    }
    image->symbol_ = std::make_shared<const SymbolImageDescription>(
        SymbolImageDescription{std::move(bundle), std::string(name), configuration, tint}
    );
    image->renderingMode_ = tint ? ImageRenderingMode::AlwaysOriginal : ImageRenderingMode::Automatic;
    variants.emplace_back(image);
    if (caches.symbols.size() > caches.symbolPruneThreshold) {
        std::erase_if(caches.symbols, [](const auto &entry) {
            return std::ranges::all_of(entry.second, [](const auto &variant) { return variant.expired(); });
        });
        caches.symbolPruneThreshold = std::max<size_t>(64, caches.symbols.size() * 2);
    }
    return image;
}
} // namespace uiui::detail
