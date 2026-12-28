//
//  GalleryCanvas.cpp
//  The Windows GalleryCanvas: a small software 2D rasterizer (three pixels per point, top-left
//  origin) drawing into premultiplied BGRA8 pixels for the gallery's image contents.
//

#include "KitGallery/Darwin/KitGallery/Gallery/Drawing/GalleryCanvas.h"
#include "Scene/ImageContent.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

class PixelSource final : public ipr::ImageSource {
    public:
    PixelSource(size_t width, size_t height, std::vector<uint8_t> pixels)
        : width_(width), height_(height), pixels_(std::move(pixels)) {}

    ipr::Size pixelSize() const override {
        return {double(width_), double(height_)};
    }

    bool rasterize(size_t width, size_t height, ipr::Size contentSize, std::vector<uint8_t> &pixels)
        const override {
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

// Straight (non-premultiplied) RGBA in [0, 1], blended like a 2D canvas.
struct Canvas {
    size_t width = 0;
    size_t height = 0;
    double scale = 3.0;
    // Premultiplied RGBA floats, top-down.
    std::vector<float> pixels;

    void reset(size_t newWidth, size_t newHeight, double newScale) {
        width = newWidth;
        height = newHeight;
        scale = newScale;
        pixels.assign(width * height * 4, 0.0f);
    }

    static float clamp01(double value) {
        if (!(value > 0.0)) {
            return 0.0f;
        }
        return static_cast<float>(std::min(1.0, value));
    }

    // Source-over of a straight colour scaled by `coverage` at a pixel.
    void blend(size_t x, size_t y, float red, float green, float blue, float alpha, float coverage) {
        if (x >= width || y >= height) {
            return;
        }
        const float sourceAlpha = alpha * coverage;
        if (sourceAlpha <= 0.0f) {
            return;
        }
        float *dst = &pixels[(y * width + x) * 4];
        const float inverse = 1.0f - sourceAlpha;
        dst[0] = red * sourceAlpha + dst[0] * inverse;
        dst[1] = green * sourceAlpha + dst[1] * inverse;
        dst[2] = blue * sourceAlpha + dst[2] * inverse;
        dst[3] = sourceAlpha + dst[3] * inverse;
    }
};

class SoftwareCanvas final : public GalleryCanvas {
    public:
    explicit SoftwareCanvas(Canvas &canvas) : canvas_(canvas) {}

    void fillRect(ipr::Rect rect, GalleryColor color) override {
        const float red = Canvas::clamp01(color.red);
        const float green = Canvas::clamp01(color.green);
        const float blue = Canvas::clamp01(color.blue);
        const float alpha = Canvas::clamp01(color.alpha);
        const double x0 = rect.origin.x * canvas_.scale;
        const double y0 = rect.origin.y * canvas_.scale;
        const double x1 = (rect.origin.x + rect.size.width) * canvas_.scale;
        const double y1 = (rect.origin.y + rect.size.height) * canvas_.scale;
        const long left = std::max<long>(0, static_cast<long>(std::floor(x0)));
        const long top = std::max<long>(0, static_cast<long>(std::floor(y0)));
        const long right = std::min<long>(static_cast<long>(canvas_.width), static_cast<long>(std::ceil(x1)));
        const long bottom = std::min<long>(static_cast<long>(canvas_.height), static_cast<long>(std::ceil(y1)));
        constexpr int kSubsamples = 4;
        for (long y = top; y < bottom; ++y) {
            for (long x = left; x < right; ++x) {
                int covered = 0;
                for (int sy = 0; sy < kSubsamples; ++sy) {
                    const double py = y + (sy + 0.5) / kSubsamples;
                    if (py < y0 || py >= y1) {
                        continue;
                    }
                    for (int sx = 0; sx < kSubsamples; ++sx) {
                        const double px = x + (sx + 0.5) / kSubsamples;
                        if (px >= x0 && px < x1) {
                            ++covered;
                        }
                    }
                }
                if (covered > 0) {
                    canvas_.blend(static_cast<size_t>(x), static_cast<size_t>(y), red, green, blue, alpha,
                                  static_cast<float>(covered) / (kSubsamples * kSubsamples));
                }
            }
        }
    }

    void fillEllipse(ipr::Rect rect, GalleryColor color) override {
        const float red = Canvas::clamp01(color.red);
        const float green = Canvas::clamp01(color.green);
        const float blue = Canvas::clamp01(color.blue);
        const float alpha = Canvas::clamp01(color.alpha);
        const double cx = (rect.origin.x + rect.size.width / 2.0) * canvas_.scale;
        const double cy = (rect.origin.y + rect.size.height / 2.0) * canvas_.scale;
        const double rx = rect.size.width / 2.0 * canvas_.scale;
        const double ry = rect.size.height / 2.0 * canvas_.scale;
        if (rx <= 0.0 || ry <= 0.0) {
            return;
        }
        const long left = std::max<long>(0, static_cast<long>(std::floor(cx - rx)));
        const long top = std::max<long>(0, static_cast<long>(std::floor(cy - ry)));
        const long right = std::min<long>(static_cast<long>(canvas_.width), static_cast<long>(std::ceil(cx + rx)));
        const long bottom = std::min<long>(static_cast<long>(canvas_.height), static_cast<long>(std::ceil(cy + ry)));
        constexpr int kSubsamples = 4;
        for (long y = top; y < bottom; ++y) {
            for (long x = left; x < right; ++x) {
                int covered = 0;
                for (int sy = 0; sy < kSubsamples; ++sy) {
                    const double py = (y + (sy + 0.5) / kSubsamples - cy) / ry;
                    for (int sx = 0; sx < kSubsamples; ++sx) {
                        const double px = (x + (sx + 0.5) / kSubsamples - cx) / rx;
                        if (px * px + py * py <= 1.0) {
                            ++covered;
                        }
                    }
                }
                if (covered > 0) {
                    canvas_.blend(static_cast<size_t>(x), static_cast<size_t>(y), red, green, blue, alpha,
                                  static_cast<float>(covered) / (kSubsamples * kSubsamples));
                }
            }
        }
    }

    void drawImage(const std::shared_ptr<const uiui::Image> &image, ipr::Rect frame) override {
        if (!image || !image->source()) {
            return;
        }
        std::vector<uint8_t> source;
        const auto size = image->pixelSize();
        if (!(size.width >= 1) || !(size.height >= 1) ||
            !image->source()->rasterize(static_cast<size_t>(size.width), static_cast<size_t>(size.height), size, source)) {
            return;
        }
        const long sourceWidth = static_cast<long>(size.width);
        const long sourceHeight = static_cast<long>(size.height);
        if (source.size() < static_cast<size_t>(sourceWidth * sourceHeight * 4)) {
            return;
        }
        const double x0 = frame.origin.x * canvas_.scale;
        const double y0 = frame.origin.y * canvas_.scale;
        const double x1 = (frame.origin.x + frame.size.width) * canvas_.scale;
        const double y1 = (frame.origin.y + frame.size.height) * canvas_.scale;
        if (!(x1 > x0) || !(y1 > y0)) {
            return;
        }
        const long left = std::max<long>(0, static_cast<long>(std::floor(x0)));
        const long top = std::max<long>(0, static_cast<long>(std::floor(y0)));
        const long right = std::min<long>(static_cast<long>(canvas_.width), static_cast<long>(std::ceil(x1)));
        const long bottom = std::min<long>(static_cast<long>(canvas_.height), static_cast<long>(std::ceil(y1)));
        const auto sample = [&](long sx, long sy, const int channel) -> float {
            sx = std::clamp(sx, 0L, sourceWidth - 1);
            sy = std::clamp(sy, 0L, sourceHeight - 1);
            return static_cast<float>(source[static_cast<size_t>((sy * sourceWidth + sx) * 4 + channel)]) / 255.0f;
        };
        for (long y = top; y < bottom; ++y) {
            for (long x = left; x < right; ++x) {
                // Bilinear sample of the premultiplied source (BGRA in memory).
                const double u = ((x + 0.5) - x0) / (x1 - x0) * sourceWidth - 0.5;
                const double v = ((y + 0.5) - y0) / (y1 - y0) * sourceHeight - 0.5;
                const long ix = static_cast<long>(std::floor(u));
                const long iy = static_cast<long>(std::floor(v));
                const float fx = static_cast<float>(u - ix);
                const float fy = static_cast<float>(v - iy);
                float channels[4] = {};
                for (int c = 0; c < 4; ++c) {
                    const float s00 = sample(ix, iy, c);
                    const float s10 = sample(ix + 1, iy, c);
                    const float s01 = sample(ix, iy + 1, c);
                    const float s11 = sample(ix + 1, iy + 1, c);
                    channels[c] = (s00 * (1 - fx) + s10 * fx) * (1 - fy) + (s01 * (1 - fx) + s11 * fx) * fy;
                }
                const float alpha = channels[3];
                if (alpha <= 0.0f) {
                    continue;
                }
                float *dst = &canvas_.pixels[static_cast<size_t>((y * canvas_.width + x) * 4)];
                const float inverse = 1.0f - alpha;
                dst[0] = channels[2] + dst[0] * inverse;
                dst[1] = channels[1] + dst[1] * inverse;
                dst[2] = channels[0] + dst[2] * inverse;
                dst[3] = alpha + dst[3] * inverse;
            }
        }
    }

    private:
    Canvas &canvas_;
};

} // namespace

std::shared_ptr<ipr::ImageContent>
makeGalleryImageContent(ipr::Size size, const std::function<void(GalleryCanvas &)> &draw) {
    constexpr double scale = 3.0;
    const auto width = static_cast<size_t>(std::ceil(size.width * scale));
    const auto height = static_cast<size_t>(std::ceil(size.height * scale));
    Canvas canvas;
    canvas.reset(width, height, scale);
    SoftwareCanvas drawing(canvas);
    draw(drawing);
    std::vector<uint8_t> pixels(width * height * 4, 0);
    for (size_t index = 0; index < width * height; ++index) {
        const float *source = &canvas.pixels[index * 4];
        const float alpha = std::clamp(source[3], 0.0f, 1.0f);
        pixels[index * 4 + 0] = static_cast<uint8_t>(std::lround(std::clamp(source[2], 0.0f, 1.0f) * 255.0f));
        pixels[index * 4 + 1] = static_cast<uint8_t>(std::lround(std::clamp(source[1], 0.0f, 1.0f) * 255.0f));
        pixels[index * 4 + 2] = static_cast<uint8_t>(std::lround(std::clamp(source[0], 0.0f, 1.0f) * 255.0f));
        pixels[index * 4 + 3] = static_cast<uint8_t>(std::lround(alpha * 255.0f));
    }
    auto result = std::make_shared<ipr::ImageContent>(std::make_shared<PixelSource>(width, height, std::move(pixels)));
    result->setScale(scale);
    return result;
}
