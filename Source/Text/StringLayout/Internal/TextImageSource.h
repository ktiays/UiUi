//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Scene/ImageContent.h"
#include "Typeset/TextLayout.h"
#include <memory>

namespace uiui::detail {
// Hands laid-out text to IPR without drawing it in advance: it keeps the finished layout, and
// draws the pixels IPR asks for when it asks, the whole canvas or one region of it. The lines are
// set once, so no region changes wrapping, truncation or baselines. Drawing runs on the thread that
// created the layout; on another thread it fails.
class TextImageSource final : public ipr::ImageSource {
    public:
    TextImageSource(
        std::shared_ptr<const typeset::TextLayout> layout,
        typeset::Size canvasSize,
        double scale,
        typeset::Point offset,
        typeset::PixelSize pixelSize
    )
        : layout_(std::move(layout)), canvasSize_(canvasSize), scale_(scale), offset_(offset),
          pixelSize_(pixelSize) {}

    ipr::Size pixelSize() const override;

    bool rasterize(
        size_t width, size_t height, ipr::Size contentSize, std::vector<uint8_t> &pixels
    ) const override;

    bool rasterizeRegion(ipr::Rect region, std::vector<uint8_t> &pixels) const override;

    // True: a commit for a render thread draws the whole canvas while it is built, on the
    // creating thread, and the render thread uploads those pixels.
    bool rasterizesOnOwningThread() const override;

    private:
    std::shared_ptr<const typeset::TextLayout> layout_;
    typeset::Size canvasSize_;
    double scale_;
    typeset::Point offset_;
    typeset::PixelSize pixelSize_;
};
} // namespace uiui::detail
