//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "Scene/SDFLayer.h"
#include "Scene/Color.h"
#include "Scene/ImageContent.h"

namespace uiui::detail::liquidLens {
void setGeometry(const std::shared_ptr<ipr::Layer> &layer, ipr::Rect rect);

/// An SDF layer under `parent` with no effect yet; `configureField` gives it its one element.
std::shared_ptr<ipr::SDFLayer> field(const std::shared_ptr<ipr::Layer> &parent);

/// Places the field's element, the lens's continuous capsule of `size`, 24 pt inside the field.
void configureField(const std::shared_ptr<ipr::SDFLayer> &field, ipr::Size size);

/// A 4 x 4 pt image of one premultiplied color. Stretched over a layer by content gravity it is a
/// solid fill whose raster never depends on the layer's size, so a resizing layer keeps its atlas
/// slot instead of re-rasterizing a path every frame.
class SolidImageSource final : public ipr::ImageSource {
    public:
    explicit SolidImageSource(ipr::Color color) : color_(color) {}

    ipr::Color color() const {
        return color_;
    }

    ipr::Size pixelSize() const override {
        return {4, 4};
    }

    bool rasterize(
        size_t width, size_t height, ipr::Size contentSize, std::vector<uint8_t> &pixels
    ) const override;

    private:
    ipr::Color color_;
};

std::shared_ptr<ipr::ImageContent> solidContent(ipr::Color color);
} // namespace uiui::detail::liquidLens
