//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Typeset/Color.h"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// The browser's text engine as Typeset reaches it: fonts, measurement and drawing through a 2D
// canvas (OffscreenCanvas), and text segmentation through Intl.Segmenter. Text crosses the bridge as
// UTF-16. Every function runs on the thread that owns the page, the only thread of the browser build.
namespace typeset::detail::canvas {
// A font by its CSS font shorthand (for example `600 17px system-ui`); the same shorthand gives the
// same index.
int fontIndex(const std::string &shorthand);

// Vertical metrics in points (one CSS pixel is one point): the font's ascent and descent from its
// bounding box, positive, and the ink heights of a capital H and a lowercase x.
struct FontMetrics {
    double ascent = 0;
    double descent = 0;
    double capHeight = 0;
    double xHeight = 0;
};

FontMetrics fontMetrics(int font);

// The advance of the text in the font with `kern` points after each character.
double measure(int font, const char16_t *text, size_t length, double kern);

enum SegmentFlag : uint8_t {
    // A grapheme cluster (composed character) starts here.
    GraphemeBoundary = 1 << 0,
    // A line may break here: after spaces, around ideographs and after hyphens, never before
    // closing punctuation.
    LineBreakOpportunity = 1 << 1,
};

// One flag set for each UTF-16 position from 0 to `length`; the end is a grapheme boundary.
std::vector<uint8_t> segment(const char16_t *text, size_t length);

// Starts drawing a region of `width` x `height` pixels whose top-left pixel is (`originX`, `originY`)
// of a canvas `scale` pixels per point, clipped to the canvas's `clipWidth` x `clipHeight` points.
void beginDrawing(
    size_t width,
    size_t height,
    double scale,
    double originX,
    double originY,
    double clipWidth,
    double clipHeight
);

// Draws the text with its baseline's start at (`x`, `y`) points. A right-to-left run is reordered by
// the browser within itself.
void drawText(
    int font,
    const char16_t *text,
    size_t length,
    double kern,
    double x,
    double y,
    Color color,
    bool rightToLeft
);

// The drawn region as premultiplied BGRA8 rows, top-down.
std::vector<uint8_t> finishDrawing(size_t width, size_t height);

// Whether the code point is a strong right-to-left character (Hebrew, Arabic and their presentation
// forms), for the paragraph direction a natural base direction resolves to.
bool isRightToLeft(char32_t character);

// Whether the code point is a strong left-to-right letter.
bool isLeftToRight(char32_t character);
} // namespace typeset::detail::canvas
