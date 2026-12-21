//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace typeset {
// Immutable pixels: top-down rows of premultiplied sRGB BGRA8 (B, G, R, A in memory), with no
// padding between rows. The scale is pixels per point.
class Bitmap {
    public:
    Bitmap(size_t width, size_t height, double scale, std::vector<uint8_t> pixels);

    size_t width() const {
        return width_;
    }

    size_t height() const {
        return height_;
    }

    double scale() const {
        return scale_;
    }

    size_t bytesPerRow() const {
        return width_ * 4;
    }

    const std::vector<uint8_t> &pixels() const {
        return pixels_;
    }

    private:
    size_t width_;
    size_t height_;
    double scale_;
    std::vector<uint8_t> pixels_;
};
} // namespace typeset
