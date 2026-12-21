//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Images/Image.h"
#include <functional>
#include <memory>

namespace ipr {
class ImageContent;
}

// An sRGB color with the double components the gallery's drawings specify.
struct GalleryColor {
    double red = 0;
    double green = 0;
    double blue = 0;
    double alpha = 1;
};

// The drawing operations of the gallery's image contents, in points with a top-left origin: Core
// Graphics on Apple platforms (GalleryCanvas.mm), the 2D canvas in the browser
// (KitGallery/Web/Drawing/GalleryCanvas.cpp).
class GalleryCanvas {
    public:
    virtual ~GalleryCanvas() = default;

    virtual void fillRect(ipr::Rect rect, GalleryColor color) = 0;

    virtual void fillEllipse(ipr::Rect rect, GalleryColor color) = 0;

    // Draws a UiUi image's pixels into `frame`.
    virtual void drawImage(const std::shared_ptr<const uiui::Image> &image, ipr::Rect frame) = 0;
};

// An image content of `size` points that `draw` paints at three pixels per point.
std::shared_ptr<ipr::ImageContent>
makeGalleryImageContent(ipr::Size size, const std::function<void(GalleryCanvas &)> &draw);
