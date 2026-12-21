//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "KitGallery/Darwin/KitGallery/Gallery/Drawing/GalleryCanvas.h"
#include "Scene/ImageContent.h"
#include <emscripten/emscripten.h>
#include <cmath>
#include <cstring>
#include <vector>

// The browser's GalleryCanvas: a 2D canvas (OffscreenCanvas) at three pixels per point with a
// top-left origin, read back as premultiplied BGRA8. Bodies use double-quoted strings only, as EM_JS
// stringifies them.

// clang-format off
EM_JS(void, gallery_canvas_begin, (int width, int height, double scale), {
    var state = globalThis.galleryCanvas;
    if (!state) {
        var canvas = new OffscreenCanvas(width, height);
        state = globalThis.galleryCanvas = {canvas: canvas, context: canvas.getContext("2d", {willReadFrequently: true})};
    }
    if (state.canvas.width != width || state.canvas.height != height) {
        state.canvas.width = width;
        state.canvas.height = height;
    }
    var context = state.context;
    context.setTransform(1, 0, 0, 1, 0, 0);
    context.clearRect(0, 0, width, height);
    context.setTransform(scale, 0, 0, scale, 0, 0);
});

EM_JS(void, gallery_canvas_fill, (int ellipse, double x, double y, double width, double height, double red, double green, double blue, double alpha), {
    var context = globalThis.galleryCanvas.context;
    var channel = function(value) {
        return Math.round(Math.min(1, Math.max(0, value)) * 255);
    };
    context.fillStyle = "rgba(" + channel(red) + "," + channel(green) + "," + channel(blue) + "," +
        Math.min(1, Math.max(0, alpha)) + ")";
    if (ellipse) {
        context.beginPath();
        context.ellipse(x + width / 2, y + height / 2, width / 2, height / 2, 0, 0, 2 * Math.PI);
        context.fill();
    } else {
        context.fillRect(x, y, width, height);
    }
});

EM_JS(void, gallery_canvas_image, (const uint8_t *pixels, int pixelWidth, int pixelHeight, double x, double y, double width, double height), {
    var image = new ImageData(pixelWidth, pixelHeight);
    var data = image.data;
    var count = pixelWidth * pixelHeight * 4;
    for (var index = 0; index < count; index += 4) {
        var alpha = HEAPU8[pixels + index + 3];
        var unpremultiply = alpha ? 255 / alpha : 0;
        data[index] = Math.round(HEAPU8[pixels + index + 2] * unpremultiply);
        data[index + 1] = Math.round(HEAPU8[pixels + index + 1] * unpremultiply);
        data[index + 2] = Math.round(HEAPU8[pixels + index] * unpremultiply);
        data[index + 3] = alpha;
    }
    var source = new OffscreenCanvas(pixelWidth, pixelHeight);
    source.getContext("2d").putImageData(image, 0, 0);
    var context = globalThis.galleryCanvas.context;
    context.imageSmoothingQuality = "high";
    context.drawImage(source, x, y, width, height);
});

EM_JS(void, gallery_canvas_finish, (int width, int height, uint8_t *out), {
    var data = globalThis.galleryCanvas.context.getImageData(0, 0, width, height).data;
    var count = width * height * 4;
    for (var index = 0; index < count; index += 4) {
        var alpha = data[index + 3];
        HEAPU8[out + index] = Math.round(data[index + 2] * alpha / 255);
        HEAPU8[out + index + 1] = Math.round(data[index + 1] * alpha / 255);
        HEAPU8[out + index + 2] = Math.round(data[index] * alpha / 255);
        HEAPU8[out + index + 3] = alpha;
    }
});
// clang-format on

namespace {
// Pixels drawn once: top-down rows of premultiplied BGRA8.
class PixelSource final : public ipr::ImageSource {
    public:
    PixelSource(size_t width, size_t height, std::vector<uint8_t> pixels)
        : width_(width), height_(height), pixels_(std::move(pixels)) {}

    ipr::Size pixelSize() const override {
        return {double(width_), double(height_)};
    }

    bool rasterize(
        size_t width, size_t height, ipr::Size contentSize, std::vector<uint8_t> &pixels
    ) const override {
        if (contentSize != pixelSize() || width < width_ || height < height_) {
            return false;
        }
        pixels.assign(width * height * 4, 0);
        for (size_t row = 0; row < height_; ++row) {
            std::memcpy(pixels.data() + row * width * 4, pixels_.data() + row * width_ * 4, width_ * 4);
        }
        return true;
    }

    private:
    size_t width_;
    size_t height_;
    std::vector<uint8_t> pixels_;
};

class BrowserCanvas final : public GalleryCanvas {
    public:
    void fillRect(ipr::Rect rect, GalleryColor color) override {
        fill(false, rect, color);
    }

    void fillEllipse(ipr::Rect rect, GalleryColor color) override {
        fill(true, rect, color);
    }

    void drawImage(const std::shared_ptr<const uiui::Image> &image, ipr::Rect frame) override {
        std::vector<uint8_t> pixels;
        const auto size = image->pixelSize();
        if (!(size.width >= 1) || !(size.height >= 1) ||
            !image->source()->rasterize(size_t(size.width), size_t(size.height), size, pixels)) {
            return;
        }
        gallery_canvas_image(
            pixels.data(),
            int(size.width),
            int(size.height),
            frame.origin.x,
            frame.origin.y,
            frame.size.width,
            frame.size.height
        );
    }

    private:
    static void fill(bool ellipse, ipr::Rect rect, GalleryColor color) {
        gallery_canvas_fill(
            ellipse ? 1 : 0,
            rect.origin.x,
            rect.origin.y,
            rect.size.width,
            rect.size.height,
            color.red,
            color.green,
            color.blue,
            color.alpha
        );
    }
};
} // namespace

std::shared_ptr<ipr::ImageContent>
makeGalleryImageContent(ipr::Size size, const std::function<void(GalleryCanvas &)> &draw) {
    const double scale = 3;
    const auto width = static_cast<size_t>(std::ceil(size.width * scale));
    const auto height = static_cast<size_t>(std::ceil(size.height * scale));
    gallery_canvas_begin(int(width), int(height), scale);
    BrowserCanvas canvas;
    draw(canvas);
    std::vector<uint8_t> pixels(width * height * 4);
    gallery_canvas_finish(int(width), int(height), pixels.data());
    auto result =
        std::make_shared<ipr::ImageContent>(std::make_shared<PixelSource>(width, height, std::move(pixels)));
    result->setScale(scale);
    return result;
}
