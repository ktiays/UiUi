//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Images/Internal/PathRasterizer.h"

namespace uiui::detail {
bool canRasterizeVectorGlyphs() {
    return false;
}

bool rasterizeVectorGlyph(
    const VectorGlyph &, double, double, double, double, size_t, size_t, std::vector<uint8_t> &
) {
    return false;
}
} // namespace uiui::detail
