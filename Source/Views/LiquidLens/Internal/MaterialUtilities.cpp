//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/LiquidLens/Internal/MaterialUtilities.h"
#include "Scene/SDFElementLayer.h"
#include <algorithm>
#include <cmath>

namespace uiui::detail::liquidLens {
using namespace ipr;

void setGeometry(const std::shared_ptr<Layer> &layer, Rect rect) {
    layer->setBounds({0, 0, rect.size.width, rect.size.height});
    layer->setPosition({rect.origin.x + rect.size.width / 2, rect.origin.y + rect.size.height / 2});
}

std::shared_ptr<SDFLayer> field(const std::shared_ptr<Layer> &parent) {
    // One element: nothing merges, so the smoothness keeps its default of zero.
    auto result = std::make_shared<SDFLayer>();
    result->setCompositesInParent(false);
    result->addSublayer(std::make_shared<SDFElementLayer>());
    parent->addSublayer(result);
    return result;
}

void configureField(const std::shared_ptr<SDFLayer> &field, Size size) {
    const Rect frame{-24, -24, size.width + 48, size.height + 48};
    if (field->bounds().size == frame.size) {
        return;
    }
    field->setFrame(frame);
    // Half the height, at most half the shorter side.
    const double r = std::min(size.height / 2, std::max(0.0, size.width) / 2);
    auto &element = static_cast<SDFElementLayer &>(*field->sublayers().front());
    element.setFrame({24, 24, size.width, size.height});
    element.setCornerRadius(r);
    element.setCornerCurve(CornerCurve::Continuous);
}

bool SolidImageSource::rasterize(size_t width, size_t height, Size, std::vector<uint8_t> &pixels) const {
    // BGRA, premultiplied, as the platform decoders produce.
    const auto channel = [](double value) {
        return static_cast<uint8_t>(std::lround(std::clamp(value, 0.0, 1.0) * 255.0));
    };
    const uint8_t alpha = channel(color_.alpha);
    const uint8_t texel[4] = {
        channel(color_.blue * color_.alpha),
        channel(color_.green * color_.alpha),
        channel(color_.red * color_.alpha),
        alpha
    };
    pixels.resize(width * height * 4);
    for (size_t i = 0; i < width * height; ++i) {
        std::copy(texel, texel + 4, pixels.data() + i * 4);
    }
    return true;
}

std::shared_ptr<ImageContent> solidContent(ipr::Color color) {
    return std::make_shared<ImageContent>(std::make_shared<SolidImageSource>(color));
}
} // namespace uiui::detail::liquidLens
