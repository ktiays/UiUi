//
//  WinFont.h
//  The storage of a Windows font: a family, size, weight and slant resolved through DirectWrite.
//

#pragma once

#include "Typeset/Font.h"
#include "Typeset/Platform/Windows/WinText.h"
#include <optional>
#include <string>

namespace typeset {

// CSS-style numeric weights for the DirectWrite weight axis.
inline int winNumericWeight(FontWeight weight) {
    switch (weight) {
        case FontWeight::UltraLight:
            return 100;
        case FontWeight::Thin:
            return 200;
        case FontWeight::Light:
            return 300;
        case FontWeight::Regular:
            return 400;
        case FontWeight::Medium:
            return 500;
        case FontWeight::Semibold:
            return 600;
        case FontWeight::Bold:
            return 700;
        case FontWeight::Heavy:
            return 800;
        case FontWeight::Black:
            return 900;
    }
    return 400;
}

struct Font::Storage {
    double pointSize = 17;
    FontWeight weight = FontWeight::Regular;
    bool italic = false;
    std::optional<double> leading;
    // The resolved family name (UTF-8); empty for the system UI font.
    std::string family;
    bool isSystem = true;
    mutable int winFont = -1;
    mutable std::optional<detail::wintext::FontMetrics> metrics;

    int font() const {
        if (winFont < 0) {
            winFont = detail::wintext::fontIndex(
                isSystem ? std::string("Segoe UI") : family, winNumericWeight(weight), italic, pointSize
            );
        }
        return winFont;
    }

    const detail::wintext::FontMetrics &fontMetrics() const {
        if (!metrics) {
            metrics = detail::wintext::fontMetrics(font());
        }
        return *metrics;
    }
};

namespace detail {
// The storage of a Windows font, which `platformFont()` exposes.
inline const Font::Storage &winFont(const Font &font) {
    return *static_cast<const Font::Storage *>(font.platformFont());
}
} // namespace detail
} // namespace typeset
