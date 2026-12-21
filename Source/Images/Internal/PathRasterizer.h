//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "Source/Resources/Internal/ResourceArchive.h"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace uiui::detail {
// False on platforms without a vector rasterizer; symbol lookups then return null.
bool canRasterizeVectorGlyphs();

// Draws the glyph's layers in order as opaque black coverage into top-down, premultiplied sRGB
// BGRA8 pixels of width x height: fill layers cover, clear layers erase. Glyph units are scaled
// by `scaleX` and `scaleY` pixels per unit and placed at `origin` pixels from the bottom-left
// corner.
bool rasterizeVectorGlyph(
    const VectorGlyph &glyph,
    double originX,
    double originY,
    double scaleX,
    double scaleY,
    size_t width,
    size_t height,
    std::vector<uint8_t> &pixels
);
} // namespace uiui::detail
