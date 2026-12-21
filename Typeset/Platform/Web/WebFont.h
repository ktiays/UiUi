//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Typeset/Font.h"
#include "Typeset/Platform/Web/CanvasText.h"
#include <optional>
#include <string>

namespace typeset {
// A browser font: the system UI family at a size, weight and slant, drawn and measured by the
// canvas. Metrics are read from the browser once, on first use.
struct Font::Storage {
    double pointSize = 17;
    FontWeight weight = FontWeight::Regular;
    bool italic = false;
    std::optional<double> leading;
    mutable int canvasFont = -1;
    mutable std::optional<detail::canvas::FontMetrics> metrics;

    // The CSS font shorthand: the system UI family, with the platform font names as fallbacks.
    std::string shorthand() const;

    int font() const {
        if (canvasFont < 0) {
            canvasFont = detail::canvas::fontIndex(shorthand());
        }
        return canvasFont;
    }

    const detail::canvas::FontMetrics &fontMetrics() const {
        if (!metrics) {
            metrics = detail::canvas::fontMetrics(font());
        }
        return *metrics;
    }
};

namespace detail {
// The storage of a browser font, which `platformFont()` exposes.
inline const Font::Storage &webFont(const Font &font) {
    return *static_cast<const Font::Storage *>(font.platformFont());
}
} // namespace detail
} // namespace typeset
