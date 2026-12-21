//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Typeset/AttributedString.h"
#include "Typeset/Bitmap.h"
#include "Typeset/Geometry.h"
#include <memory>
#include <optional>
#include <vector>

namespace typeset {
struct LayoutConstraints {
    // The area lines are set in. Lines wrap at the width; the height and the line limit decide
    // which lines are visible. The first line is always visible, even when it is taller.
    Size size{1000000, 1000000};
    // The most lines to show; zero shows every line that fits.
    size_t maximumNumberOfLines = 0;
};

struct LineMetrics {
    // UTF-16 offsets of the source text the line shows. A truncated line covers the source range it
    // replaces.
    size_t location = 0;
    size_t length = 0;
    // The line's origin: the start of its baseline.
    Point baseline;
    double width = 0;
    double ascent = 0;
    double descent = 0;
    double leading = 0;
    bool truncated = false;
};

struct HitTestResult {
    size_t utf16Offset = 0;
    size_t lineIndex = 0;
    bool isInside = false;
};

struct CaretOffsets {
    // Two positions can differ at a bidirectional text boundary.
    double primary = 0;
    double secondary = 0;
};

// Text set into lines by the platform typesetter, as a CTFrame: font fallback, shaping, bidirectional
// ordering, line breaking and truncation happen once, and measurement, hit testing and drawing use
// the same lines. Immutable. Queries that reach the platform objects (hit testing, carets and
// rasterization) must run on the creating thread.
class TextLayout final {
    public:
    // Whether this build has a platform typesetter. Without one, create returns null.
    static bool isSupported();

    // Null for invalid UTF-8, non-finite or nonpositive constraints, invalid attributes, or an
    // unsupported platform. An empty string gives a layout with no lines.
    static std::shared_ptr<const TextLayout>
    create(const AttributedString &string, const LayoutConstraints &constraints = {});

    ~TextLayout();

    // The widest line and the bottom of the last visible line, including its leading.
    Size size() const;

    const std::vector<LineMetrics> &lines() const;

    // Whether text was left over or a line is wider than the constraint.
    bool isOverflowing() const;

    // Whether the last line was truncated with an ellipsis.
    bool isTruncated() const;

    size_t utf16Length() const;

    // The nearest insertion boundary between composed characters, in layout coordinates.
    std::optional<HitTestResult> hitTest(Point point) const;

    // Caret positions of a boundary within a line; null inside a composed character or on a
    // truncated line.
    std::optional<CaretOffsets> caretOffsets(size_t lineIndex, size_t utf16Offset) const;

    // Whether the calling thread created this layout, as the queries that reach the platform
    // objects require.
    bool isCreatingThread() const;

    // The pixels of a canvas of this size at this scale: each side rounded up. Null when the size
    // or the scale is not valid.
    static std::optional<PixelSize> canvasPixelSize(Size canvasSize, double scale);

    // Draws the lines into a transparent canvas of this size, clipped to it, moved by the offset.
    std::shared_ptr<const Bitmap> rasterize(Size canvasSize, double scale, Point offset = {}) const;

    // The pixels of `region` of that canvas: the bitmap `rasterize` draws, cut to the region, for a
    // canvas of any size (color emoji bitmaps within one level where the region cuts them); only
    // the region's pixels are allocated, and only the lines that can reach the region are drawn. Null when
    // the region is empty, reaches outside the canvas pixels, or exceeds the bitmap limits.
    std::shared_ptr<const Bitmap>
    rasterize(Size canvasSize, double scale, Point offset, PixelRect region) const;

    struct Storage;

    private:
    explicit TextLayout(std::shared_ptr<const Storage> storage);

    std::shared_ptr<const Storage> storage_;
};
} // namespace typeset
