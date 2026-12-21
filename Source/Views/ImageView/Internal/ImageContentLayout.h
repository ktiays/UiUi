//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Images/Image.h"
#include "Scene/Layer.h"
#include <memory>

namespace uiui::detail {
class ImageContentLayout {
    public:
    static ImageContentLayout layoutForSource(
        const std::shared_ptr<const Image> &source,
        ipr::ContentGravity gravity,
        double preferredScale,
        ipr::Size size
    );

    // The layer contents; null when the image is not drawn at this size.
    const std::shared_ptr<ipr::ImageContent> &contents() const;

    bool hasContents() const;

    const ipr::AffineTransform &contentsTransform() const;

    double contentsScaleFactor() const;

    // The size the contents are drawn at, in points.
    ipr::Size renderSize() const;

    private:
    std::shared_ptr<ipr::ImageContent> contents_;
    ipr::AffineTransform contentsTransform_;
    double contentsScaleFactor_ = 1;
    ipr::Size renderSize_;
};
} // namespace uiui::detail
