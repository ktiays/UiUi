//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Images/Image.h"
#include "UiUi/Resources/ResourceBundle.h"
#include "UiUi/Views/ImageView/ImageView.h"
#include "Tests/Resources/ResourceArchiveWriter.h"
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#include <algorithm>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

using namespace uiui;

namespace {
void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

// A PNG of `width` x `height` opaque pixels whose red and green encode the row and blue the column.
std::vector<uint8_t> coordinatePNG(size_t width, size_t height) {
    std::vector<uint8_t> pixels(width * height * 4);
    for (size_t y = 0; y < height; ++y) {
        for (size_t x = 0; x < width; ++x) {
            uint8_t *pixel = pixels.data() + (y * width + x) * 4;
            pixel[0] = uint8_t(y & 0xFF);
            pixel[1] = uint8_t(y >> 8);
            pixel[2] = uint8_t(x);
            pixel[3] = 255;
        }
    }
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef bitmap = CGBitmapContextCreate(
        pixels.data(), width, height, 8, width * 4, space, kCGImageAlphaPremultipliedLast
    );
    CGImageRef image = CGBitmapContextCreateImage(bitmap);
    CFMutableDataRef data = CFDataCreateMutable(kCFAllocatorDefault, 0);
    CGImageDestinationRef destination =
        CGImageDestinationCreateWithData(data, CFSTR("public.png"), 1, nullptr);
    CGImageDestinationAddImage(destination, image, nullptr);
    CGImageDestinationFinalize(destination);
    std::vector<uint8_t> png(CFDataGetBytePtr(data), CFDataGetBytePtr(data) + CFDataGetLength(data));
    CFRelease(destination);
    CFRelease(data);
    CGImageRelease(image);
    CGContextRelease(bitmap);
    CGColorSpaceRelease(space);
    return png;
}

// The rows of `region` cut from a whole top-down BGRA8 raster `width` pixels wide.
std::vector<uint8_t> cut(const std::vector<uint8_t> &whole, size_t width, ipr::Rect region) {
    std::vector<uint8_t> pixels;
    for (size_t row = 0; row < size_t(region.size.height); ++row) {
        const auto begin = whole.begin() +
                           ptrdiff_t(((size_t(region.origin.y) + row) * width + size_t(region.origin.x)) * 4);
        pixels.insert(pixels.end(), begin, begin + ptrdiff_t(size_t(region.size.width) * 4));
    }
    return pixels;
}

// Counts which rasterization IPR's calls reach, forwarding to a solid source.
class CountingSource final : public ipr::ImageSource {
    public:
    ipr::Size pixelSize() const override {
        return {40, 3000};
    }

    bool rasterize(size_t width, size_t height, ipr::Size, std::vector<uint8_t> &pixels) const override {
        ++wholeRequests;
        pixels.assign(width * height * 4, 200);
        return true;
    }

    bool rasterizeRegion(ipr::Rect region, std::vector<uint8_t> &pixels) const override {
        ++regionRequests;
        pixels.assign(size_t(region.size.width) * size_t(region.size.height) * 4, 200);
        return true;
    }

    mutable int wholeRequests = 0;
    mutable int regionRequests = 0;
};

// A decoded image draws a region from its decoded pixels, and a tint draws its source's region:
// neither rasterizes the whole image for a region IPR asks for.
void imageRegions() {
    const auto png = coordinatePNG(300, 6000);
    const auto image = Image::fromData(png);
    require(image && image->pixelSize() == ipr::Size{300, 6000}, "The tall PNG did not decode");
    std::vector<uint8_t> whole;
    require(image->source()->rasterize(300, 6000, {300, 6000}, whole), "The tall PNG did not rasterize");
    std::vector<uint8_t> pixels;
    for (const ipr::Rect region :
         {ipr::Rect{0, 0, 300, 6000},
          ipr::Rect{0, 0, 300, 1800},
          ipr::Rect{0, 2999, 300, 1800},
          ipr::Rect{0, 4200, 300, 1800},
          ipr::Rect{17, 5999, 283, 1},
          ipr::Rect{299, 0, 1, 6000}}) {
        require(image->source()->rasterizeRegion(region, pixels), "A decoded region was not drawn");
        require(pixels == cut(whole, 300, region), "A decoded region differs from the whole image");
    }
    require(
        !image->source()->rasterizeRegion({0, 5000, 300, 1001}, pixels) &&
            !image->source()->rasterizeRegion({0.5, 0, 10, 10}, pixels) &&
            !image->source()->rasterizeRegion({0, 0, 0, 10}, pixels),
        "A decoded region outside the image or of partial pixels was drawn"
    );
    auto counting = std::make_shared<CountingSource>();
    const auto tinted = Image::fromSource(counting)->withTintColor({0, 1, 0, 1});
    require(tinted->source()->rasterizeRegion({0, 1000, 40, 600}, pixels), "A tinted region was not drawn");
    require(
        counting->regionRequests == 1 && counting->wholeRequests == 0,
        "A tinted region rasterized the whole source"
    );
    require(
        pixels.size() == 40 * 600 * 4 && pixels[1] == 200 && pixels[0] == 0 && pixels[3] == 200,
        "A tinted region was not tinted"
    );
}
} // namespace

int main() {
    try {
        // A 1 x 2 PNG: an opaque red row above an opaque blue row.
        const std::vector<uint8_t> twoRows{0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00,
                                           0x0d, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00,
                                           0x00, 0x02, 0x08, 0x06, 0x00, 0x00, 0x00, 0x99, 0x81, 0xb6, 0x27,
                                           0x00, 0x00, 0x00, 0x11, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63,
                                           0xf8, 0xcf, 0xc0, 0x00, 0x44, 0x0c, 0xff, 0xff, 0x03, 0x00, 0x11,
                                           0xf8, 0x03, 0xfd, 0x75, 0x02, 0x2e, 0x48, 0x00, 0x00, 0x00, 0x00,
                                           0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};
        const auto oriented = Image::fromData(twoRows);
        require(oriented && oriented->pixelSize() == ipr::Size{1, 2}, "Two-row image decode failed");
        std::vector<uint8_t> decoded;
        require(oriented->source()->rasterize(1, 2, {1, 2}, decoded), "Two-row image rasterization failed");
        // BGRA8, first row first: the decoder keeps the file's top row at the top.
        require(decoded[2] == 255 && decoded[0] == 0, "Decoded images must keep their top row first");
        require(decoded[4] == 255 && decoded[6] == 0, "Decoded images must keep their bottom row last");
        const auto &bundle = ResourceBundle::builtIn();
        // The built-in archive has only the scale 3 variant; lower requests select it.
        auto image = Image::named("Switch/Track", bundle, ImageSymbolConfiguration::withDisplayScale(2));
        require(
            image && image->scale() == 3 && image->pixelSize() == ipr::Size{1890, 3} &&
                image->size() == ipr::Size{630, 1},
            "Image pixel/point size mismatch"
        );
        require(
            Image::named("Switch/Track", bundle, ImageSymbolConfiguration::withDisplayScale(4)) == image,
            "Live named images do not share decoded storage"
        );
        require(Image::named("Switch/Track", bundle) == image, "The default display scale did not select 3");
        require(!Image::named("missing", bundle), "Missing resource produced an image");
        require(!image->isSymbolImage() && !image->hasBaseline(), "A bitmap reported symbol properties");
        require(!Image::fromData({}) && !Image::fromData(twoRows, 0), "Invalid data or scale accepted");
        const std::vector<uint8_t> bad = {0, 1, 2};
        require(
            !Image::fromData(bad) && !Image::fromFile("/definitely-missing-uiui-image.png"),
            "Invalid encoded image accepted"
        );
        const auto variants = ResourceBundle::fromData(
            testing::writeArchive(
                {testing::archiveImage("sample", 1, twoRows), testing::archiveImage("sample", 3, twoRows)}
            )
        );
        require(variants != nullptr, "A valid image archive was rejected");
        const auto sample = [&](double scale) {
            return Image::named("sample", *variants, ImageSymbolConfiguration::withDisplayScale(scale));
        };
        require(
            sample(1)->scale() == 1 && sample(2)->scale() == 3 && sample(4)->scale() == 3,
            "Scale variant selection failed"
        );
        require(!sample(std::numeric_limits<double>::quiet_NaN()), "Non-finite scale accepted");
        require(
            !ResourceBundle::fromData(
                testing::writeArchive(
                    {testing::archiveImage("same", 1, twoRows), testing::archiveImage("same", 1, twoRows)}
                )
            ),
            "Duplicate resource identity accepted"
        );
        auto content = image->makeContent();
        std::vector<uint8_t> pixels;
        require(content->copyPixels(1890, 3, pixels), "Decoded image did not rasterize");
        // Green fades to transparent above the separate gray base. BGRA is premultiplied.
        require(pixels[1] > 190 && pixels[3] == 255, "On plateau was not decoded in BGRA order");
        const size_t off = (1890 - 1) * 4;
        require(pixels[off + 3] == 0 && pixels[off + 1] == 0, "Off plateau was not transparent");
        const size_t middle = 945 * 4;
        require(
            pixels[middle + 3] > 120 && pixels[middle + 3] < 136 && pixels[middle + 1] > 90 &&
                pixels[middle + 1] < 110,
            "Gradient alpha was not premultiplied"
        );
        auto view = std::make_shared<ImageView>(image);
        require(view->sizeThatFits({1, 1}) == image->size(), "ImageView lost intrinsic image size");
        view->setFrame({10, 20, 630, 31});
        auto original = view->layer()->content();
        require(original != nullptr, "ImageView did not draw its image");
        view->setFrame({50, 20, 630, 31});
        require(view->layer()->content() == original, "Moving an image replaced its raster content");
        view->setImage(image);
        require(view->layer()->content() == original, "Setting the same image invalidated content");
        view->setImage(nullptr);
        require(
            !view->layer()->content() && view->sizeThatFits({}) == ipr::Size{},
            "Clearing an image left content"
        );
        auto second = image->makeContent();
        second->setScale(2);
        require(content->scale() == 3 && image->scale() == 3, "Mutable display state escaped into Image");
        std::shared_ptr<const Image> survivor;
        {
            auto temporary = ResourceBundle::fromData(
                testing::writeArchive({testing::archiveImage("temporary", 3, twoRows)})
            );
            survivor = Image::named("temporary", *temporary);
        }
        require(
            survivor && survivor->makeContent()->copyPixels(1, 2, pixels),
            "Image depended on destroyed resource bytes"
        );
        // Tinting replaces color and keeps coverage; the rendering mode follows the request.
        const auto tinted = oriented->withTintColor({0, 1, 0, 0.5f});
        require(
            tinted->renderingMode() == ImageRenderingMode::AlwaysOriginal && !tinted->rendersAsTemplate(),
            "A tinted image kept a template rendering mode"
        );
        require(tinted->source()->rasterize(1, 2, {1, 2}, decoded), "A tinted image did not rasterize");
        require(
            decoded[0] == 0 && decoded[1] == 128 && decoded[2] == 0 && decoded[3] == 128 && decoded[5] == 128,
            "Tinting did not write the premultiplied color at the source alpha"
        );
        const auto templated = oriented->withRenderingMode(ImageRenderingMode::AlwaysTemplate);
        require(
            templated->rendersAsTemplate() && templated->source() == oriented->source() &&
                oriented->withRenderingMode(ImageRenderingMode::Automatic) == oriented,
            "Rendering mode copies must share pixels and return the image for its own mode"
        );
        auto tintedView = std::make_shared<ImageView>(templated);
        tintedView->setFrame({0, 0, templated->size().width, templated->size().height});
        const auto untintedContent = tintedView->layer()->content();
        tintedView->setTintColor(Color{1, 0, 0, 1});
        require(
            tintedView->image() == templated && tintedView->layer()->content() != untintedContent,
            "ImageView did not tint a template image"
        );
        imageRegions();
        std::cout << "Image and resource tests passed\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
