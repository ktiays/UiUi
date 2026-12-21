//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Images/Internal/TintedImageSource.h"
#include <algorithm>
#include <cmath>

namespace uiui::detail {
void tintCoverage(std::vector<uint8_t> &pixels, ipr::Color color) {
    const auto unit = [](float value) { return std::clamp(value, 0.f, 1.f); };
    const float alpha = unit(color.alpha);
    const float premultiplied[] = {
        unit(color.blue) * alpha, unit(color.green) * alpha, unit(color.red) * alpha, alpha
    };
    for (size_t index = 0; index + 3 < pixels.size(); index += 4) {
        const float coverage = pixels[index + 3] / 255.f;
        for (size_t channel = 0; channel < 4; ++channel) {
            pixels[index + channel] =
                static_cast<uint8_t>(std::lround(premultiplied[channel] * coverage * 255));
        }
    }
}

TintedImageSource::TintedImageSource(std::shared_ptr<const ipr::ImageSource> source, ipr::Color color)
    : source_(std::move(source)), color_(color) {}

ipr::Size TintedImageSource::pixelSize() const {
    return source_->pixelSize();
}

bool TintedImageSource::rasterizesOnOwningThread() const {
    return source_->rasterizesOnOwningThread();
}

bool TintedImageSource::rasterize(
    size_t width, size_t height, ipr::Size contentSize, std::vector<uint8_t> &pixels
) const {
    if (!source_->rasterize(width, height, contentSize, pixels)) {
        return false;
    }
    tintCoverage(pixels, color_);
    return true;
}

bool TintedImageSource::rasterizeRegion(ipr::Rect region, std::vector<uint8_t> &pixels) const {
    if (!source_->rasterizeRegion(region, pixels)) {
        return false;
    }
    tintCoverage(pixels, color_);
    return true;
}
} // namespace uiui::detail
