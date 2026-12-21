//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Typeset/Bitmap.h"
#include <stdexcept>

namespace typeset {
Bitmap::Bitmap(size_t width, size_t height, double scale, std::vector<uint8_t> pixels)
    : width_(width), height_(height), scale_(scale), pixels_(std::move(pixels)) {
    if (pixels_.size() != width_ * height_ * 4) {
        throw std::invalid_argument("A bitmap needs four bytes per pixel");
    }
}
} // namespace typeset
