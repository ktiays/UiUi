//
//  Created by ktiays on 2026/11/18.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Typeset/Color.h"
#include <jni.h>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace typeset::android {

// Registers the JVM and static graphics helper class (`me.ktiays.uiui.AndroidPlatformGraphics`)
// that measures, segments, and rasterizes text on Android. Standalone native executables without
// an attached JVM leave this unset, in which case `TextLayout::isSupported()` reports false.
void setJavaBridge(JavaVM *vm, jclass graphicsClass);

} // namespace typeset::android

namespace typeset::detail::android {

bool isAvailable();

int fontIndex(const std::string &family, double pointSize, int weight, bool italic);

bool hasNamedFont(const std::string &name);

struct FontMetrics {
    double ascent = 0;
    double descent = 0;
    double capHeight = 0;
    double xHeight = 0;
};

FontMetrics fontMetrics(int font);

double measure(int font, const char16_t *text, size_t length, double kern);

enum SegmentFlag : uint8_t {
    GraphemeBoundary = 1 << 0,
    LineBreakOpportunity = 1 << 1,
};

std::vector<uint8_t> segment(const char16_t *text, size_t length);

void beginDrawing(
    size_t width,
    size_t height,
    double scale,
    double originX,
    double originY,
    double clipWidth,
    double clipHeight
);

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

std::vector<uint8_t> finishDrawing(size_t width, size_t height);

bool isRightToLeft(char32_t character);

bool isLeftToRight(char32_t character);

} // namespace typeset::detail::android
