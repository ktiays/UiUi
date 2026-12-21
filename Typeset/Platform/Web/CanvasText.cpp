//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Typeset/Platform/Web/CanvasText.h"
#include <emscripten/emscripten.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <optional>
#include <unordered_map>

// The JavaScript half keeps its state in `globalThis.typesetCanvas`: the registered fonts, a 1 x 1
// canvas for measurement, a canvas for drawing and the segmenters. JavaScript strings are built from
// UTF-16 code units in the module's memory. Bodies use double-quoted strings only, as EM_JS
// stringifies them through the C preprocessor.

// clang-format off
EM_JS(void, typeset_canvas_install, (), {
    if (globalThis.typesetCanvas) {
        return;
    }
    var state = {
        fonts: [],
        measureContext: null,
        measureFont: -1,
        measureSpacing: "",
        drawCanvas: null,
        drawContext: null,
        graphemes: null,
        words: null
    };
    state.string = function(pointer, length) {
        var start = pointer >> 1;
        var result = "";
        for (var offset = 0; offset < length; offset += 4096) {
            var end = Math.min(length, offset + 4096);
            result += String.fromCharCode.apply(null, HEAPU16.subarray(start + offset, start + end));
        }
        return result;
    };
    state.spacing = function(kern) {
        return kern ? kern + "px" : "0px";
    };
    state.measurer = function() {
        if (!state.measureContext) {
            state.measureContext = new OffscreenCanvas(1, 1).getContext("2d");
        }
        return state.measureContext;
    };
    state.isSpace = function(code) {
        return code == 32 || code == 9 || code == 0x3000;
    };
    state.isIdeographic = function(code) {
        return (code >= 0x2E80 && code <= 0x9FFF) || (code >= 0xAC00 && code <= 0xD7AF) ||
            (code >= 0xD800 && code <= 0xDFFF) || (code >= 0xF900 && code <= 0xFAFF) ||
            (code >= 0xFF00 && code <= 0xFFEF);
    };
    state.closing = ")]}»’”,.!?:;…、。，．！？：；」』】〉》）ー";
    state.opening = "([{«‘“「『【〈《（";
    state.breaks = function(before, after, wordLike) {
        if (state.isSpace(after)) {
            return false;
        }
        if (state.isSpace(before)) {
            return true;
        }
        if (state.closing.indexOf(String.fromCharCode(after)) >= 0 ||
            state.opening.indexOf(String.fromCharCode(before)) >= 0) {
            return false;
        }
        if (state.isIdeographic(before) || state.isIdeographic(after)) {
            return true;
        }
        return wordLike && (before == 45 || before == 0x2013 || before == 0x2014 || before == 47);
    };
    globalThis.typesetCanvas = state;
});

EM_JS(int, typeset_canvas_register_font, (const char *shorthand), {
    var state = globalThis.typesetCanvas;
    state.fonts.push(UTF8ToString(shorthand));
    return state.fonts.length - 1;
});

EM_JS(void, typeset_canvas_font_metrics, (int font, double *out), {
    var state = globalThis.typesetCanvas;
    var context = state.measurer();
    context.font = state.fonts[font];
    context["letterSpacing"] = "0px";
    state.measureFont = font;
    state.measureSpacing = "0px";
    var line = context.measureText("Hxg");
    var capital = context.measureText("H");
    var small = context.measureText("x");
    var index = out >> 3;
    HEAPF64[index] = line["fontBoundingBoxAscent"];
    HEAPF64[index + 1] = line["fontBoundingBoxDescent"];
    HEAPF64[index + 2] = capital["actualBoundingBoxAscent"];
    HEAPF64[index + 3] = small["actualBoundingBoxAscent"];
});

EM_JS(double, typeset_canvas_measure, (int font, const char16_t *text, int length, double kern), {
    var state = globalThis.typesetCanvas;
    var context = state.measurer();
    if (state.measureFont != font) {
        context.font = state.fonts[font];
        state.measureFont = font;
    }
    var spacing = state.spacing(kern);
    if (state.measureSpacing != spacing) {
        context["letterSpacing"] = spacing;
        state.measureSpacing = spacing;
    }
    return context.measureText(state.string(text, length)).width;
});

EM_JS(void, typeset_canvas_segment, (const char16_t *text, int length, uint8_t *out), {
    var state = globalThis.typesetCanvas;
    if (!state.graphemes) {
        state.graphemes = new Intl.Segmenter(undefined, {granularity: "grapheme"});
        state.words = new Intl.Segmenter(undefined, {granularity: "word"});
    }
    var string = state.string(text, length);
    HEAPU8.fill(0, out, out + length + 1);
    for (var grapheme of state.graphemes.segment(string)) {
        HEAPU8[out + grapheme.index] |= 1;
    }
    HEAPU8[out + length] |= 1;
    for (var word of state.words.segment(string)) {
        var index = word.index;
        if (index > 0 && state.breaks(string.charCodeAt(index - 1), string.charCodeAt(index), word.isWordLike)) {
            HEAPU8[out + index] |= 2;
        }
    }
});

EM_JS(void, typeset_canvas_begin, (int width, int height, double scale, double originX, double originY, double clipWidth, double clipHeight), {
    var state = globalThis.typesetCanvas;
    var nextDimension = function(current, required) {
        if (current >= required && (current <= 2048 || required > 2048)) {
            return current;
        }
        return required <= 2048 ? ((required + 63) & ~63) : required;
    };
    if (!state.drawCanvas) {
        state.drawCanvas = new OffscreenCanvas(nextDimension(0, width), nextDimension(0, height));
        state.drawContext = state.drawCanvas.getContext("2d", {willReadFrequently: true});
    } else {
        var targetWidth = nextDimension(state.drawCanvas.width, width);
        var targetHeight = nextDimension(state.drawCanvas.height, height);
        if (state.drawCanvas.width != targetWidth || state.drawCanvas.height != targetHeight) {
            state.drawCanvas.width = targetWidth;
            state.drawCanvas.height = targetHeight;
        }
    }
    var context = state.drawContext;
    context.setTransform(1, 0, 0, 1, 0, 0);
    context.clearRect(0, 0, width, height);
    context.setTransform(scale, 0, 0, scale, -originX, -originY);
    context.beginPath();
    context.rect(0, 0, clipWidth, clipHeight);
    context.save();
    context.clip();
    context.textBaseline = "alphabetic";
    context.textAlign = "left";
});

EM_JS(void, typeset_canvas_draw, (int font, const char16_t *text, int length, double kern, double x, double y, double red, double green, double blue, double alpha, int rightToLeft), {
    var state = globalThis.typesetCanvas;
    var context = state.drawContext;
    var channel = function(value) {
        return Math.round(Math.min(1, Math.max(0, value)) * 255);
    };
    context.font = state.fonts[font];
    context["letterSpacing"] = state.spacing(kern);
    context.direction = rightToLeft ? "rtl" : "ltr";
    context.fillStyle = "rgba(" + channel(red) + "," + channel(green) + "," + channel(blue) + "," +
        Math.min(1, Math.max(0, alpha)) + ")";
    context.fillText(state.string(text, length), x, y);
});

EM_JS(void, typeset_canvas_finish, (int width, int height, uint8_t *out), {
    var state = globalThis.typesetCanvas;
    var context = state.drawContext;
    context.restore();
    var data = context.getImageData(0, 0, width, height).data;
    var count = width * height * 4;
    // `out` is zero-initialized by the caller, so transparent pixels can be skipped and premultiplication
    // uses exact integer division by 255 (`Math.round(c * alpha / 255)`).
    for (var index = 0; index < count; index += 4) {
        var alpha = data[index + 3];
        if (alpha == 0) {
            continue;
        }
        var target = out + index;
        if (alpha == 255) {
            HEAPU8[target] = data[index + 2];
            HEAPU8[target + 1] = data[index + 1];
            HEAPU8[target + 2] = data[index];
            HEAPU8[target + 3] = 255;
            continue;
        }
        var blue = data[index + 2] * alpha + 128;
        var green = data[index + 1] * alpha + 128;
        var red = data[index] * alpha + 128;
        HEAPU8[target] = (blue + (blue >> 8)) >> 8;
        HEAPU8[target + 1] = (green + (green >> 8)) >> 8;
        HEAPU8[target + 2] = (red + (red >> 8)) >> 8;
        HEAPU8[target + 3] = alpha;
    }
});
// clang-format on

namespace typeset::detail::canvas {
namespace {
constexpr size_t kMaxCachedTextLength = 128;
constexpr size_t kMeasureCacheSets = 1024;
constexpr size_t kSegmentCacheSets = 256;

struct MeasureCacheEntry {
    uint64_t hash = 0;
    int font = -1;
    uint64_t kernBits = 0;
    std::u16string text;
    double width = 0;
    uint32_t stamp = 0;
};

struct SegmentCacheEntry {
    uint64_t hash = 0;
    std::u16string text;
    std::vector<uint8_t> flags;
    uint32_t stamp = 0;
};

uint64_t hashUTF16(uint64_t seed, const char16_t *text, size_t length) {
    uint64_t hash = seed;
    for (size_t index = 0; index < length; ++index) {
        hash ^= static_cast<uint64_t>(text[index]);
        hash *= 1099511628211ULL;
    }
    return hash;
}

uint64_t normalizedDoubleBits(double value) {
    return std::bit_cast<uint64_t>(value == 0.0 ? 0.0 : value);
}

bool textEquals(const std::u16string &cached, const char16_t *text, size_t length) {
    return cached.size() == length &&
           (length == 0 || std::memcmp(cached.data(), text, length * sizeof(char16_t)) == 0);
}

void install() {
    static const bool installed = [] {
        typeset_canvas_install();
        return true;
    }();
    (void)installed;
}
} // namespace

int fontIndex(const std::string &shorthand) {
    install();
    static std::unordered_map<std::string, int> fonts;
    if (const auto found = fonts.find(shorthand); found != fonts.end()) {
        return found->second;
    }
    const int index = typeset_canvas_register_font(shorthand.c_str());
    fonts.emplace(shorthand, index);
    return index;
}

FontMetrics fontMetrics(int font) {
    install();
    static std::vector<std::optional<FontMetrics>> metricsCache;
    if (font >= 0 && static_cast<size_t>(font) < metricsCache.size() && metricsCache[font]) {
        return *metricsCache[font];
    }
    double values[4] = {};
    typeset_canvas_font_metrics(font, values);
    const FontMetrics metrics{values[0], values[1], values[2], values[3]};
    if (font >= 0) {
        if (static_cast<size_t>(font) >= metricsCache.size()) {
            metricsCache.resize(static_cast<size_t>(font) + 1);
        }
        metricsCache[font] = metrics;
    }
    return metrics;
}

double measure(int font, const char16_t *text, size_t length, double kern) {
    if (length == 0) {
        return 0;
    }
    install();
    if (length <= kMaxCachedTextLength) {
        static std::array<std::array<MeasureCacheEntry, 2>, kMeasureCacheSets> cache;
        static uint32_t clock = 0;
        const uint64_t kernBits = normalizedDoubleBits(kern);
        uint64_t hash = 14695981039346656037ULL;
        hash ^= static_cast<uint64_t>(font);
        hash *= 1099511628211ULL;
        hash ^= kernBits;
        hash *= 1099511628211ULL;
        hash = hashUTF16(hash, text, length);
        auto &ways = cache[hash & (kMeasureCacheSets - 1)];
        for (auto &entry : ways) {
            if (entry.stamp != 0 && entry.hash == hash && entry.font == font && entry.kernBits == kernBits &&
                textEquals(entry.text, text, length)) {
                entry.stamp = ++clock;
                return entry.width;
            }
        }
        const double width = typeset_canvas_measure(font, text, static_cast<int>(length), kern);
        MeasureCacheEntry &victim = ways[0].stamp <= ways[1].stamp ? ways[0] : ways[1];
        victim.hash = hash;
        victim.font = font;
        victim.kernBits = kernBits;
        victim.text.assign(text, length);
        victim.width = width;
        victim.stamp = ++clock;
        return width;
    }
    return typeset_canvas_measure(font, text, static_cast<int>(length), kern);
}

std::vector<uint8_t> segment(const char16_t *text, size_t length) {
    if (length == 0) {
        return {GraphemeBoundary};
    }
    install();
    if (length <= kMaxCachedTextLength) {
        static std::array<std::array<SegmentCacheEntry, 2>, kSegmentCacheSets> cache;
        static uint32_t clock = 0;
        const uint64_t hash = hashUTF16(14695981039346656037ULL, text, length);
        auto &ways = cache[hash & (kSegmentCacheSets - 1)];
        for (auto &entry : ways) {
            if (entry.stamp != 0 && entry.hash == hash && textEquals(entry.text, text, length)) {
                entry.stamp = ++clock;
                return entry.flags;
            }
        }
        std::vector<uint8_t> flags(length + 1, 0);
        typeset_canvas_segment(text, static_cast<int>(length), flags.data());
        SegmentCacheEntry &victim = ways[0].stamp <= ways[1].stamp ? ways[0] : ways[1];
        victim.hash = hash;
        victim.text.assign(text, length);
        victim.flags = flags;
        victim.stamp = ++clock;
        return flags;
    }
    std::vector<uint8_t> flags(length + 1, 0);
    typeset_canvas_segment(text, static_cast<int>(length), flags.data());
    return flags;
}

void beginDrawing(
    size_t width,
    size_t height,
    double scale,
    double originX,
    double originY,
    double clipWidth,
    double clipHeight
) {
    install();
    typeset_canvas_begin(
        static_cast<int>(width), static_cast<int>(height), scale, originX, originY, clipWidth, clipHeight
    );
}

void drawText(
    int font,
    const char16_t *text,
    size_t length,
    double kern,
    double x,
    double y,
    Color color,
    bool rightToLeft
) {
    if (length == 0) {
        return;
    }
    typeset_canvas_draw(
        font,
        text,
        static_cast<int>(length),
        kern,
        x,
        y,
        color.red,
        color.green,
        color.blue,
        color.alpha,
        rightToLeft ? 1 : 0
    );
}

std::vector<uint8_t> finishDrawing(size_t width, size_t height) {
    std::vector<uint8_t> pixels(width * height * 4);
    typeset_canvas_finish(static_cast<int>(width), static_cast<int>(height), pixels.data());
    return pixels;
}

bool isRightToLeft(char32_t character) {
    return (character >= 0x0590 && character <= 0x08FF) || (character >= 0xFB1D && character <= 0xFDFF) ||
           (character >= 0xFE70 && character <= 0xFEFF) || (character >= 0x10800 && character <= 0x10FFF) ||
           (character >= 0x1E800 && character <= 0x1EFFF);
}

bool isLeftToRight(char32_t character) {
    if ((character >= 'A' && character <= 'Z') || (character >= 'a' && character <= 'z')) {
        return true;
    }
    // Letters of the other scripts, short of the punctuation, symbol and emoji blocks.
    return character >= 0x00C0 && !isRightToLeft(character) &&
           !(character >= 0x2000 && character <= 0x2BFF) && !(character >= 0x3000 && character <= 0x303F) &&
           !(character >= 0xFE00 && character <= 0xFE0F) && !(character >= 0x1F000 && character <= 0x1FFFF);
}
} // namespace typeset::detail::canvas
