//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <cstddef>

namespace typeset {
// Points, with a top-left origin and y growing downwards.
struct Point {
    double x = 0;
    double y = 0;

    bool operator==(const Point &) const = default;
};

struct Size {
    double width = 0;
    double height = 0;

    bool operator==(const Size &) const = default;
};

struct Rect {
    Point origin;
    Size size;

    bool operator==(const Rect &) const = default;
};

// Whole pixels of a bitmap.
struct PixelSize {
    size_t width = 0;
    size_t height = 0;

    bool operator==(const PixelSize &) const = default;
};

// Whole pixels of a bitmap, with a top-left origin and y growing downwards.
struct PixelRect {
    size_t x = 0;
    size_t y = 0;
    size_t width = 0;
    size_t height = 0;

    bool operator==(const PixelRect &) const = default;
};
} // namespace typeset
