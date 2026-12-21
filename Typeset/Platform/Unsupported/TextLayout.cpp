//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Typeset/TextLayout.h"
#include "Typeset/Source/Validation.h"

namespace typeset {
struct TextLayout::Storage {};

TextLayout::TextLayout(std::shared_ptr<const Storage> storage) : storage_(std::move(storage)) {}

TextLayout::~TextLayout() = default;

bool TextLayout::isSupported() {
    return false;
}

std::shared_ptr<const TextLayout> TextLayout::create(const AttributedString &, const LayoutConstraints &) {
    return nullptr;
}

Size TextLayout::size() const {
    return {};
}

const std::vector<LineMetrics> &TextLayout::lines() const {
    static const std::vector<LineMetrics> empty;
    return empty;
}

bool TextLayout::isOverflowing() const {
    return false;
}

bool TextLayout::isTruncated() const {
    return false;
}

size_t TextLayout::utf16Length() const {
    return 0;
}

std::optional<HitTestResult> TextLayout::hitTest(Point) const {
    return std::nullopt;
}

std::optional<CaretOffsets> TextLayout::caretOffsets(size_t, size_t) const {
    return std::nullopt;
}

bool TextLayout::isCreatingThread() const {
    return true;
}

std::optional<PixelSize> TextLayout::canvasPixelSize(Size canvasSize, double scale) {
    return detail::canvasPixelSize(canvasSize, scale);
}

std::shared_ptr<const Bitmap> TextLayout::rasterize(Size, double, Point) const {
    return nullptr;
}

std::shared_ptr<const Bitmap> TextLayout::rasterize(Size, double, Point, PixelRect) const {
    return nullptr;
}
} // namespace typeset
