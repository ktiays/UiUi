//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Images/Internal/HorizontallyFlippedImageSource.h"
#include <algorithm>
#include <cmath>

namespace uiui::detail {
namespace {
// Mirrors the first `columns` pixels of each row of a `width` pixel wide BGRA8 buffer.
void mirrorRows(std::vector<uint8_t> &pixels, size_t width, size_t columns) {
    const size_t rows = width > 0 ? pixels.size() / (width * 4) : 0;
    for (size_t row = 0; row < rows; ++row) {
        uint8_t *start = pixels.data() + row * width * 4;
        for (size_t left = 0, right = columns; left + 1 < right; ++left, --right) {
            std::swap_ranges(start + left * 4, start + left * 4 + 4, start + (right - 1) * 4);
        }
    }
}
} // namespace

HorizontallyFlippedImageSource::HorizontallyFlippedImageSource(std::shared_ptr<const ipr::ImageSource> source)
    : source_(std::move(source)) {}

std::shared_ptr<const ipr::ImageSource>
HorizontallyFlippedImageSource::flipping(std::shared_ptr<const ipr::ImageSource> source) {
    if (const auto flipped = std::dynamic_pointer_cast<const HorizontallyFlippedImageSource>(source)) {
        return flipped->source_;
    }
    return std::make_shared<HorizontallyFlippedImageSource>(std::move(source));
}

ipr::Size HorizontallyFlippedImageSource::pixelSize() const {
    return source_->pixelSize();
}

bool HorizontallyFlippedImageSource::rasterizesOnOwningThread() const {
    return source_->rasterizesOnOwningThread();
}

bool HorizontallyFlippedImageSource::rasterize(
    size_t width, size_t height, ipr::Size contentSize, std::vector<uint8_t> &pixels
) const {
    if (!source_->rasterize(width, height, contentSize, pixels)) {
        return false;
    }
    // The image covers the first whole columns; the caller replicates the edge beyond them.
    const size_t columns = std::min(width, static_cast<size_t>(std::floor(std::max(contentSize.width, 0.0))));
    mirrorRows(pixels, width, columns);
    return true;
}

bool HorizontallyFlippedImageSource::rasterizeRegion(ipr::Rect region, std::vector<uint8_t> &pixels) const {
    const double width = pixelSize().width;
    const ipr::Rect mirrored{
        width - region.origin.x - region.size.width, region.origin.y, region.size.width, region.size.height
    };
    if (!source_->rasterizeRegion(mirrored, pixels)) {
        return false;
    }
    const auto columns = static_cast<size_t>(region.size.width);
    mirrorRows(pixels, columns, columns);
    return true;
}
} // namespace uiui::detail
