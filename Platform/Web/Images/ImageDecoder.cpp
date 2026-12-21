//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Images/Internal/ImageDecoder.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <utility>

// The browser decodes images only asynchronously, so the browser build decodes PNG and JPEG data
// itself with the stb_image that ships in the Emscripten SDK (third_party/stb_image.h, cmake/Web.cmake
// adds its directory). That decoder is old (v2.08) and is meant for the application's own resources:
// UiUi.resources and the built-in archive. Pixels are taken as sRGB; embedded color profiles and gamma
// are ignored.
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#endif
#include <stb_image.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

namespace uiui::detail {
namespace {
using StbiBuffer = std::unique_ptr<stbi_uc, void (*)(void *)>;

// Decoded pixels: top-down rows of premultiplied BGRA8, as the Apple decoder's source keeps them.
class DecodedImageSource final : public ipr::ImageSource {
    public:
    DecodedImageSource(size_t width, size_t height, bool opaque, StbiBuffer pixels)
        : width_(width), height_(height), opaque_(opaque), pixels_(std::move(pixels)) {}

    ipr::Size pixelSize() const override {
        return {double(width_), double(height_)};
    }

    bool isOpaque() const override {
        return opaque_;
    }

    bool rasterize(
        size_t width, size_t height, ipr::Size contentSize, std::vector<uint8_t> &pixels
    ) const override {
        if (contentSize != pixelSize() || width < width_ || height < height_ || width > SIZE_MAX / 4 ||
            height > SIZE_MAX / (width * 4)) {
            return false;
        }
        if (width == width_ && height == height_) {
            pixels.resize(width * height * 4);
            std::memcpy(pixels.data(), pixels_.get(), width * height * 4);
            return true;
        }
        pixels.assign(width * height * 4, 0);
        for (size_t y = 0; y < height_; ++y) {
            std::memcpy(pixels.data() + y * width * 4, pixels_.get() + y * width_ * 4, width_ * 4);
        }
        return true;
    }

    bool rasterizeRegion(ipr::Rect region, std::vector<uint8_t> &pixels) const override {
        if (!(region.origin.x >= 0) || !(region.origin.y >= 0) || !(region.size.width >= 1) ||
            !(region.size.height >= 1) || region.origin.x + region.size.width > double(width_) ||
            region.origin.y + region.size.height > double(height_) ||
            region.origin.x != std::floor(region.origin.x) ||
            region.origin.y != std::floor(region.origin.y) ||
            region.size.width != std::floor(region.size.width) ||
            region.size.height != std::floor(region.size.height)) {
            return false;
        }
        const auto x = size_t(region.origin.x);
        const auto y = size_t(region.origin.y);
        const auto width = size_t(region.size.width);
        const auto height = size_t(region.size.height);
        pixels.resize(width * height * 4);
        for (size_t row = 0; row < height; ++row) {
            std::memcpy(
                pixels.data() + row * width * 4, pixels_.get() + ((y + row) * width_ + x) * 4, width * 4
            );
        }
        return true;
    }

    private:
    size_t width_;
    size_t height_;
    bool opaque_;
    StbiBuffer pixels_;
};
} // namespace

std::shared_ptr<const ipr::ImageSource> decodeImage(std::span<const uint8_t> data) {
    if (data.empty() || data.size() > 64 * 1024 * 1024) {
        return nullptr;
    }
    int width = 0;
    int height = 0;
    int channels = 0;
    const auto length = static_cast<int>(data.size());
    if (!stbi_info_from_memory(data.data(), length, &width, &height, &channels) || width <= 0 ||
        height <= 0 || double(width) * double(height) > 16 * 1024 * 1024) {
        return nullptr;
    }
    stbi_uc *decoded = stbi_load_from_memory(data.data(), length, &width, &height, &channels, 4);
    if (!decoded) {
        return nullptr;
    }
    StbiBuffer pixels(decoded, stbi_image_free);
    const size_t count = size_t(width) * size_t(height);
    bool opaque = true;
    uint8_t *bytes = pixels.get();
    if (channels == 1 || channels == 3) {
        for (size_t index = 0; index < count; ++index) {
            uint32_t word = 0;
            std::memcpy(&word, bytes + index * 4, sizeof(word));
            word = (word & 0xFF00FF00u) | ((word & 0x00FF0000u) >> 16) | ((word & 0x000000FFu) << 16);
            std::memcpy(bytes + index * 4, &word, sizeof(word));
        }
    } else {
        for (size_t index = 0; index < count; ++index) {
            uint8_t *pixel = bytes + index * 4;
            const unsigned alpha = pixel[3];
            if (alpha == 255) {
                std::swap(pixel[0], pixel[2]);
            } else if (alpha == 0) {
                opaque = false;
                uint32_t zero = 0;
                std::memcpy(pixel, &zero, sizeof(zero));
            } else {
                opaque = false;
                const unsigned red = pixel[0] * alpha + 128;
                const unsigned green = pixel[1] * alpha + 128;
                const unsigned blue = pixel[2] * alpha + 128;
                pixel[0] = uint8_t((blue + (blue >> 8)) >> 8);
                pixel[1] = uint8_t((green + (green >> 8)) >> 8);
                pixel[2] = uint8_t((red + (red >> 8)) >> 8);
            }
        }
    }
    return std::make_shared<DecodedImageSource>(size_t(width), size_t(height), opaque, std::move(pixels));
}
} // namespace uiui::detail
