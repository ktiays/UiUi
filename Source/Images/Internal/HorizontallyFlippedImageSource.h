//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "Scene/ImageContent.h"

namespace uiui::detail {
// Draws another source mirrored left to right, as UIKit draws an image whose orientation is
// UIImageOrientationUpMirrored.
class HorizontallyFlippedImageSource final : public ipr::ImageSource {
    public:
    explicit HorizontallyFlippedImageSource(std::shared_ptr<const ipr::ImageSource> source);

    // The source mirrored once more: a flipped source's own source, otherwise a flipped wrapper.
    static std::shared_ptr<const ipr::ImageSource> flipping(std::shared_ptr<const ipr::ImageSource> source);

    ipr::Size pixelSize() const override;
    bool rasterize(
        size_t width, size_t height, ipr::Size contentSize, std::vector<uint8_t> &pixels
    ) const override;
    // The wrapped source's mirrored region, mirrored.
    bool rasterizeRegion(ipr::Rect region, std::vector<uint8_t> &pixels) const override;
    // The wrapped source's requirement.
    bool rasterizesOnOwningThread() const override;

    private:
    std::shared_ptr<const ipr::ImageSource> source_;
};
} // namespace uiui::detail
