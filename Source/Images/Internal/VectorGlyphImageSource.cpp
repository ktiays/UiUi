//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Images/Internal/VectorGlyphImageSource.h"
#include "Source/Images/Internal/PathRasterizer.h"
#include "Source/Images/Internal/TintedImageSource.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace uiui::detail {
namespace {
constexpr double maximumPixels = 16 * 1024 * 1024;

struct Extent {
    double pixels;
    double origin;
    double content;
};

// The box covers both the content bounds and the alignment rect, which badge symbols extend
// past the content.
Extent pixelExtent(double origin, double length, double content) {
    const double leading = std::round(std::max(origin, 0.0));
    const double trailing = std::round(std::max(content - origin - length, 0.0));
    // A small tolerance keeps exact pixel sizes from rounding up through float noise.
    const double alignment = std::ceil(length - 1e-6);
    return {leading + alignment + trailing, leading, alignment};
}
} // namespace

std::shared_ptr<const VectorGlyphImageSource> VectorGlyphImageSource::create(
    std::shared_ptr<const VectorGlyph> glyph, double pointSize, double displayScale, ipr::Color color
) {
    if (!glyph || !std::isfinite(pointSize) || !(pointSize > 0) || !std::isfinite(displayScale) ||
        !(displayScale > 0)) {
        return nullptr;
    }
    const double scale = pointSize * displayScale;
    const auto horizontal =
        pixelExtent(glyph->alignmentX * scale, glyph->alignmentWidth * scale, glyph->contentWidth * scale);
    const auto vertical =
        pixelExtent(glyph->alignmentY * scale, glyph->alignmentHeight * scale, glyph->contentHeight * scale);
    const double width = horizontal.pixels;
    const double height = vertical.pixels;
    if (!(width >= 1) || !(height >= 1) || width * height > maximumPixels) {
        return nullptr;
    }
    std::shared_ptr<VectorGlyphImageSource> source(new VectorGlyphImageSource);
    source->scaleX_ = scale;
    source->scaleY_ = scale;
    source->color_ = color;
    source->width_ = static_cast<size_t>(width);
    source->height_ = static_cast<size_t>(height);
    source->contentWidth_ = horizontal.content;
    source->contentHeight_ = vertical.content;
    source->originX_ = horizontal.origin;
    source->originY_ = vertical.origin;
    source->baseline_ = source->originY_ + std::round(glyph->baselineOffset * scale);
    source->glyph_ = std::move(glyph);
    return source;
}

std::shared_ptr<const VectorGlyphImageSource> VectorGlyphImageSource::contentRendition() const {
    std::shared_ptr<VectorGlyphImageSource> source(new VectorGlyphImageSource(*this));
    source->width_ = static_cast<size_t>(contentWidth_);
    source->height_ = static_cast<size_t>(contentHeight_);
    source->originX_ = 0;
    source->originY_ = 0;
    source->baseline_ = baseline_ - originY_;
    return source;
}

std::shared_ptr<const VectorGlyphImageSource>
VectorGlyphImageSource::renditionWithPixelSize(size_t width, size_t height) const {
    if (width == 0 || height == 0 || double(width) * double(height) > maximumPixels ||
        !(glyph_->alignmentWidth > 0) || !(glyph_->alignmentHeight > 0)) {
        return nullptr;
    }
    std::shared_ptr<VectorGlyphImageSource> source(new VectorGlyphImageSource(*this));
    // Glyph units start at the alignment rect's bottom-left corner.
    source->scaleX_ = double(width) / glyph_->alignmentWidth;
    source->scaleY_ = double(height) / glyph_->alignmentHeight;
    source->width_ = width;
    source->height_ = height;
    source->contentWidth_ = double(width);
    source->contentHeight_ = double(height);
    source->originX_ = 0;
    source->originY_ = 0;
    source->baseline_ = glyph_->baselineOffset * source->scaleY_;
    return source;
}

ipr::Size VectorGlyphImageSource::contentPixelSize() const {
    return {contentWidth_, contentHeight_};
}

VectorGlyphImageSource::PixelInsets VectorGlyphImageSource::contentInsets() const {
    // Glyph units run y up from the bottom edge.
    return {
        double(height_) - originY_ - contentHeight_,
        originX_,
        originY_,
        double(width_) - originX_ - contentWidth_,
    };
}

ipr::Size VectorGlyphImageSource::pixelSize() const {
    return {double(width_), double(height_)};
}

double VectorGlyphImageSource::baselinePixels() const {
    return baseline_;
}

bool VectorGlyphImageSource::rasterize(
    size_t width, size_t height, ipr::Size contentSize, std::vector<uint8_t> &pixels
) const {
    if (contentSize != pixelSize() || width < width_ || height < height_ || width > SIZE_MAX / 4 ||
        height > SIZE_MAX / (width * 4)) {
        return false;
    }
    std::vector<uint8_t> glyphPixels;
    if (!rasterizeVectorGlyph(*glyph_, originX_, originY_, scaleX_, scaleY_, width_, height_, glyphPixels)) {
        return false;
    }
    tintCoverage(glyphPixels, color_);
    if (width == width_ && height == height_) {
        pixels = std::move(glyphPixels);
        return true;
    }
    pixels.assign(width * height * 4, 0);
    for (size_t y = 0; y < height_; ++y) {
        std::memcpy(pixels.data() + y * width * 4, glyphPixels.data() + y * width_ * 4, width_ * 4);
    }
    return true;
}
} // namespace uiui::detail
