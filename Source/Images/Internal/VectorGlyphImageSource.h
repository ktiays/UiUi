//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "Source/Resources/Internal/ResourceArchive.h"
#include "Scene/Color.h"
#include "Scene/ImageContent.h"

namespace uiui::detail {
class VectorGlyphImageSource final : public ipr::ImageSource {
    public:
    struct PixelInsets {
        double top = 0;
        double left = 0;
        double bottom = 0;
        double right = 0;
    };

    // Null when the resulting image is empty or larger than 16 million pixels.
    static std::shared_ptr<const VectorGlyphImageSource>
    create(std::shared_ptr<const VectorGlyph> glyph, double pointSize, double displayScale, ipr::Color color);

    std::shared_ptr<const VectorGlyphImageSource> contentRendition() const;
    // The content drawn over `width` x `height` pixels, scaling the unrounded reference alignment rect
    // onto the target on each axis. Returns null for an empty or oversized target.
    std::shared_ptr<const VectorGlyphImageSource> renditionWithPixelSize(size_t width, size_t height) const;
    // The content (the rounded alignment rect) in pixels.
    ipr::Size contentPixelSize() const;
    // The margins around the content in pixels.
    PixelInsets contentInsets() const;

    ipr::Size pixelSize() const override;
    bool rasterize(
        size_t width, size_t height, ipr::Size contentSize, std::vector<uint8_t> &pixels
    ) const override;
    // In pixels from the bottom edge.
    double baselinePixels() const;

    private:
    VectorGlyphImageSource() = default;

    std::shared_ptr<const VectorGlyph> glyph_;
    double scaleX_ = 1;
    double scaleY_ = 1;
    ipr::Color color_;
    size_t width_ = 0;
    size_t height_ = 0;
    double contentWidth_ = 0;
    double contentHeight_ = 0;
    double originX_ = 0;
    double originY_ = 0;
    double baseline_ = 0;
};
} // namespace uiui::detail
