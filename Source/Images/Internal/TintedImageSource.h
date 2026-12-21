//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "Scene/Color.h"
#include "Scene/ImageContent.h"

namespace uiui::detail {
// Replaces premultiplied BGRA8 pixels with `color` at each pixel's alpha.
void tintCoverage(std::vector<uint8_t> &pixels, ipr::Color color);

// Draws another source's coverage in one color: every pixel becomes the color at the source
// pixel's alpha.
class TintedImageSource final : public ipr::ImageSource {
    public:
    TintedImageSource(std::shared_ptr<const ipr::ImageSource> source, ipr::Color color);

    ipr::Size pixelSize() const override;
    bool rasterize(
        size_t width, size_t height, ipr::Size contentSize, std::vector<uint8_t> &pixels
    ) const override;
    // The wrapped source's region, tinted: the tint depends on each pixel's coverage alone.
    bool rasterizeRegion(ipr::Rect region, std::vector<uint8_t> &pixels) const override;
    // The wrapped source's requirement.
    bool rasterizesOnOwningThread() const override;

    private:
    std::shared_ptr<const ipr::ImageSource> source_;
    ipr::Color color_;
};
} // namespace uiui::detail
