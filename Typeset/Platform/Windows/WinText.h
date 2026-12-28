//
//  WinText.h
//  The DirectWrite/Direct2D text engine as Typeset reaches it on Windows: font registration and
//  metrics, measurement, text segmentation (grapheme clusters and line-break opportunities) and
//  rasterization into premultiplied BGRA8 bitmaps.
//

#pragma once

#include "Typeset/Color.h"
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace typeset::detail::wintext {

// A font by family name, CSS-style numeric weight (100 UltraLight .. 900 Black), slant and size.
// The same description gives the same index.
int fontIndex(const std::string &family, int weight, bool italic, double pointSize);

// Whether the system has a font family with this name.
bool findFamily(const std::string &family);

// Vertical metrics in points: ascent and descent from the baseline (positive) and the heights of a
// capital H and a lowercase x.
struct FontMetrics {
    double ascent = 0;
    double descent = 0;
    double capHeight = 0;
    double xHeight = 0;
};

FontMetrics fontMetrics(int font);

// The advance of the text in the font, with `kern` points after each character.
double measure(int font, const char16_t *text, size_t length, double kern);

enum SegmentFlag : uint8_t {
    // A grapheme cluster (composed character) starts here.
    GraphemeBoundary = 1 << 0,
    // A line may break before this UTF-16 position.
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
// the shaper within itself.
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

} // namespace typeset::detail::wintext
