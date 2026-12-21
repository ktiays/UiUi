//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Text/StringLayout/StringLayout.h"
#include "Source/Text/StringLayout/Internal/TextImageSource.h"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace uiui {
namespace detail {
ipr::Size TextImageSource::pixelSize() const {
    return {double(pixelSize_.width), double(pixelSize_.height)};
}

bool TextImageSource::rasterize(
    size_t width, size_t height, ipr::Size contentSize, std::vector<uint8_t> &pixels
) const {
    if (contentSize != pixelSize() || width < pixelSize_.width || height < pixelSize_.height ||
        width > SIZE_MAX / 4 || height > SIZE_MAX / (width * 4) || !layout_->isCreatingThread()) {
        return false;
    }
    const auto bitmap = layout_->rasterize(canvasSize_, scale_, offset_);
    if (!bitmap || bitmap->width() != pixelSize_.width || bitmap->height() != pixelSize_.height) {
        return false;
    }
    pixels.assign(width * height * 4, 0);
    const auto &source = bitmap->pixels();
    for (size_t y = 0; y < pixelSize_.height; ++y) {
        std::memcpy(
            pixels.data() + y * width * 4, source.data() + y * pixelSize_.width * 4, pixelSize_.width * 4
        );
    }
    return true;
}

bool TextImageSource::rasterizeRegion(ipr::Rect region, std::vector<uint8_t> &pixels) const {
    if (!layout_->isCreatingThread() || !(region.origin.x >= 0) || !(region.origin.y >= 0) ||
        !(region.size.width >= 1) || !(region.size.height >= 1)) {
        return false;
    }
    const typeset::PixelRect pixelRegion{
        static_cast<size_t>(region.origin.x),
        static_cast<size_t>(region.origin.y),
        static_cast<size_t>(region.size.width),
        static_cast<size_t>(region.size.height),
    };
    const auto bitmap = layout_->rasterize(canvasSize_, scale_, offset_, pixelRegion);
    if (!bitmap) {
        return false;
    }
    pixels = bitmap->pixels();
    return true;
}

bool TextImageSource::rasterizesOnOwningThread() const {
    return true;
}
} // namespace detail

namespace {
typeset::Color resolve(const Color &color, const TraitCollection &traits) {
    const auto components = color.components(traits);
    return {components.red, components.green, components.blue, components.alpha};
}
} // namespace

StringLayout::StringLayout(std::shared_ptr<const typeset::TextLayout> layout) : layout_(std::move(layout)) {}

std::shared_ptr<const StringLayout> StringLayout::create(
    const AttributedString &string,
    const TraitCollection &traits,
    const typeset::LayoutConstraints &constraints,
    const TextAttributes &defaults
) {
    typeset::AttributedString resolved;
    const auto font = defaults.font.value_or(Font());
    const auto color = defaults.foregroundColor.value_or(Color::label());
    const auto paragraph = defaults.paragraphStyle.value_or(ParagraphStyle{});
    for (const auto &run : string.runs()) {
        typeset::TextAttributes attributes;
        attributes.font = run.attributes.font.value_or(font).typesetFont();
        attributes.foregroundColor = resolve(run.attributes.foregroundColor.value_or(color), traits);
        attributes.paragraphStyle = run.attributes.paragraphStyle.value_or(paragraph);
        attributes.kern = run.attributes.kern != 0 ? run.attributes.kern : defaults.kern;
        resolved.append(run.text, attributes);
    }
    auto layout = typeset::TextLayout::create(resolved, constraints);
    if (!layout) {
        return nullptr;
    }
    return std::shared_ptr<const StringLayout>(new StringLayout(std::move(layout)));
}

ipr::Size StringLayout::size() const {
    const auto size = layout_->size();
    return {size.width, size.height};
}

const std::vector<typeset::LineMetrics> &StringLayout::lines() const {
    return layout_->lines();
}

bool StringLayout::isTruncated() const {
    return layout_->isTruncated();
}

bool StringLayout::isOverflowing() const {
    return layout_->isOverflowing();
}

std::shared_ptr<const Image>
StringLayout::image(ipr::Size canvasSize, double scale, ipr::Point offset) const {
    const typeset::Size canvas{canvasSize.width, canvasSize.height};
    const auto pixelSize = typeset::TextLayout::canvasPixelSize(canvas, scale);
    if (!pixelSize || !std::isfinite(offset.x) || !std::isfinite(offset.y)) {
        return nullptr;
    }
    // Nothing is drawn here: IPR asks for the whole canvas or, when it is large, the region its
    // draws show.
    return Image::fromSource(
        std::make_shared<detail::TextImageSource>(
            layout_, canvas, scale, typeset::Point{offset.x, offset.y}, *pixelSize
        ),
        scale
    );
}
} // namespace uiui
