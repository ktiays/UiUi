//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Typeset/AttributedString.h"
#include "Typeset/Geometry.h"
#include <cmath>
#include <optional>

namespace typeset::detail {
// Limits shared by every backend.
constexpr double maximumLayoutExtent = 1000000;
constexpr size_t maximumRunBytes = 16 * 1024 * 1024;
constexpr double maximumBitmapExtent = 16384;
constexpr double maximumBitmapPixels = 16 * 1024 * 1024;
// A canvas can be larger than any one bitmap: only a region of it is drawn at a time.
constexpr double maximumCanvasPixelExtent = 1024 * 1024 * 1024;

inline bool isFinite(double value) {
    return std::isfinite(value);
}

inline bool isValidSize(Size size) {
    return isFinite(size.width) && isFinite(size.height) && size.width > 0 && size.height > 0;
}

inline bool isValidColor(Color color) {
    return isFinite(color.red) && isFinite(color.green) && isFinite(color.blue) && isFinite(color.alpha);
}

inline bool isValidParagraphStyle(const ParagraphStyle &style) {
    for (const double value :
         {style.lineSpacing,
          style.paragraphSpacing,
          style.paragraphSpacingBefore,
          style.minimumLineHeight,
          style.maximumLineHeight,
          style.lineHeightMultiple,
          style.firstLineHeadIndent,
          style.headIndent}) {
        if (!isFinite(value) || value < 0) {
            return false;
        }
    }
    return true;
}

inline bool isValidAttributes(const TextAttributes &attributes) {
    return isValidColor(attributes.foregroundColor) && isFinite(attributes.kern) &&
           isValidParagraphStyle(attributes.paragraphStyle);
}

inline bool isValidConstraints(Size size) {
    return isValidSize(size) && size.width <= maximumLayoutExtent && size.height <= maximumLayoutExtent;
}

// Font weights on the platform weight axis (UIFontWeight).
inline double weightValue(FontWeight weight) {
    switch (weight) {
        case FontWeight::UltraLight:
            return -0.8;
        case FontWeight::Thin:
            return -0.6;
        case FontWeight::Light:
            return -0.4;
        case FontWeight::Regular:
            return 0;
        case FontWeight::Medium:
            return 0.23;
        case FontWeight::Semibold:
            return 0.3;
        case FontWeight::Bold:
            return 0.4;
        case FontWeight::Heavy:
            return 0.56;
        case FontWeight::Black:
            return 0.62;
    }
    return 0;
}

inline FontWeight nearestWeight(double value) {
    constexpr FontWeight weights[] = {
        FontWeight::UltraLight,
        FontWeight::Thin,
        FontWeight::Light,
        FontWeight::Regular,
        FontWeight::Medium,
        FontWeight::Semibold,
        FontWeight::Bold,
        FontWeight::Heavy,
        FontWeight::Black
    };
    FontWeight nearest = FontWeight::Regular;
    double distance = INFINITY;
    for (const auto weight : weights) {
        const double candidate = std::abs(weightValue(weight) - value);
        if (candidate < distance) {
            distance = candidate;
            nearest = weight;
        }
    }
    return nearest;
}

// The pixels of a canvas: each side rounded up, as a bitmap of the canvas has them.
inline std::optional<PixelSize> canvasPixelSize(Size canvasSize, double scale) {
    if (!isValidSize(canvasSize) || !isFinite(scale) || scale <= 0) {
        return std::nullopt;
    }
    const double width = std::ceil(canvasSize.width * scale);
    const double height = std::ceil(canvasSize.height * scale);
    if (!isFinite(width) || !isFinite(height) || width < 1 || height < 1 ||
        width > maximumCanvasPixelExtent || height > maximumCanvasPixelExtent) {
        return std::nullopt;
    }
    return PixelSize{static_cast<size_t>(width), static_cast<size_t>(height)};
}
} // namespace typeset::detail
