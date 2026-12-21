//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Images/Internal/PathRasterizer.h"
#include <emscripten/emscripten.h>

// Vector glyphs drawn with the browser's 2D canvas, as the Apple build draws them with Core Graphics:
// glyph units are y up from the bottom-left corner, fill layers cover in opaque black and clear
// layers erase. Bodies use double-quoted strings only, as EM_JS stringifies them.

// clang-format off
EM_JS(void, uiui_path_begin, (int width, int height, double originX, double originY, double scaleX, double scaleY), {
    var state = globalThis.uiuiPathCanvas;
    var nextDimension = function(current, required) {
        if (current >= required && (current <= 2048 || required > 2048)) {
            return current;
        }
        return required <= 2048 ? ((required + 63) & ~63) : required;
    };
    if (!state) {
        var canvas = new OffscreenCanvas(nextDimension(0, width), nextDimension(0, height));
        state = globalThis.uiuiPathCanvas = {canvas: canvas, context: canvas.getContext("2d", {willReadFrequently: true})};
    } else {
        var targetWidth = nextDimension(state.canvas.width, width);
        var targetHeight = nextDimension(state.canvas.height, height);
        if (state.canvas.width != targetWidth || state.canvas.height != targetHeight) {
            state.canvas.width = targetWidth;
            state.canvas.height = targetHeight;
        }
    }
    var context = state.context;
    context.setTransform(1, 0, 0, 1, 0, 0);
    context.globalCompositeOperation = "source-over";
    context.clearRect(0, 0, width, height);
    context.setTransform(scaleX, 0, 0, -scaleY, originX, height - originY);
    context.fillStyle = "#000";
});

EM_JS(void, uiui_path_fill, (const uint8_t *verbs, int verbCount, const float *points, int clear, int evenOdd), {
    var context = globalThis.uiuiPathCanvas.context;
    var path = new Path2D();
    var point = points >> 2;
    for (var index = 0; index < verbCount; ++index) {
        switch (HEAPU8[verbs + index]) {
            case 0:
                path.moveTo(HEAPF32[point], HEAPF32[point + 1]);
                point += 2;
                break;
            case 1:
                path.lineTo(HEAPF32[point], HEAPF32[point + 1]);
                point += 2;
                break;
            case 2:
                path.quadraticCurveTo(HEAPF32[point], HEAPF32[point + 1], HEAPF32[point + 2], HEAPF32[point + 3]);
                point += 4;
                break;
            case 3:
                path.bezierCurveTo(HEAPF32[point], HEAPF32[point + 1], HEAPF32[point + 2], HEAPF32[point + 3],
                    HEAPF32[point + 4], HEAPF32[point + 5]);
                point += 6;
                break;
            default:
                path.closePath();
                break;
        }
    }
    context.globalCompositeOperation = clear ? "destination-out" : "source-over";
    context.fill(path, evenOdd ? "evenodd" : "nonzero");
});

EM_JS(void, uiui_path_finish, (int width, int height, uint8_t *out), {
    var data = globalThis.uiuiPathCanvas.context.getImageData(0, 0, width, height).data;
    var count = width * height * 4;
    // Fill layers draw opaque black (#000) and `out` is zeroed beforehand, so only coverage alpha
    // needs to be written.
    for (var index = 3; index < count; index += 4) {
        HEAPU8[out + index] = data[index];
    }
});
// clang-format on

namespace uiui::detail {
bool canRasterizeVectorGlyphs() {
    return true;
}

bool rasterizeVectorGlyph(
    const VectorGlyph &glyph,
    double originX,
    double originY,
    double scaleX,
    double scaleY,
    size_t width,
    size_t height,
    std::vector<uint8_t> &pixels
) {
    if (width == 0 || height == 0 || width > 16384 || height > 16384) {
        return false;
    }
    static_assert(
        static_cast<int>(VectorGlyph::Verb::Move) == 0 && static_cast<int>(VectorGlyph::Verb::Line) == 1 &&
        static_cast<int>(VectorGlyph::Verb::Quad) == 2 && static_cast<int>(VectorGlyph::Verb::Cubic) == 3
    );
    uiui_path_begin(static_cast<int>(width), static_cast<int>(height), originX, originY, scaleX, scaleY);
    for (const auto &layer : glyph.layers) {
        uiui_path_fill(
            reinterpret_cast<const uint8_t *>(layer.verbs.data()),
            static_cast<int>(layer.verbs.size()),
            layer.points.data(),
            layer.operation == VectorGlyph::Operation::Clear ? 1 : 0,
            layer.fillRule == VectorGlyph::FillRule::EvenOdd ? 1 : 0
        );
    }
    pixels.assign(width * height * 4, 0);
    uiui_path_finish(static_cast<int>(width), static_cast<int>(height), pixels.data());
    return true;
}
} // namespace uiui::detail
