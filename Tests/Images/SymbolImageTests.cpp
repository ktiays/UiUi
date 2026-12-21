//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Images/Image.h"
#include "UiUi/Resources/ResourceBundle.h"
#include "UiUi/Views/ImageView/ImageView.h"
#include "Tests/Resources/ResourceArchiveWriter.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

#ifndef UIUI_TESTS_EXPECT_SYSTEM_RESOURCES
#define UIUI_TESTS_EXPECT_SYSTEM_RESOURCES 1
#endif

using namespace uiui;

namespace {
void require(bool condition, const std::string &message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

bool near(double value, double expected) {
    return std::abs(value - expected) < 1e-9;
}

std::vector<uint8_t> pixelsOf(const std::shared_ptr<const Image> &image) {
    std::vector<uint8_t> pixels;
    const auto size = image->pixelSize();
    require(
        image->source()->rasterize(size_t(size.width), size_t(size.height), size, pixels),
        "A symbol image did not rasterize"
    );
    return pixels;
}

// Expected symbol sizes and baselines at display scale 3 for reference configurations.
void matchesUIKitMetrics() {
    struct Expectation {
        const char *name;
        double width;
        double height;
        double baseline;
    };

    const Expectation expectations[] = {
        {"chevron.backward", 49, 69, 16},
        {"checkmark", 73, 68, 16},
        {"ellipsis", 73, 25, -5},
        {"house.fill", 95, 81, 22},
        {"minus", 70, 20, -8},
    };
    const auto configuration =
        ImageSymbolConfiguration::withPointSize(17, ImageSymbolWeight::Semibold, ImageSymbolScale::Large);
    for (const auto &expectation : expectations) {
        const auto image = Image::systemNamed(expectation.name, configuration);
        require(image != nullptr, std::string("Missing system symbol ") + expectation.name);
        require(
            image->scale() == 3 && image->pixelSize() == ipr::Size{expectation.width, expectation.height},
            std::string("Symbol size differs from UIKit for ") + expectation.name
        );
        require(
            image->hasBaseline() && near(image->baselineOffsetFromBottom() * 3, expectation.baseline),
            std::string("Symbol baseline differs from UIKit for ") + expectation.name
        );
    }
}

void systemSymbols() {
    const auto image = Image::systemNamed("checkmark");
    require(image && image->isSymbolImage(), "The default configuration did not resolve a symbol");
    const auto explicitSize = ImageSymbolConfiguration::withPointSize(17, ImageSymbolWeight::Regular);
    const auto configured = Image::systemNamed("checkmark", explicitSize);
    require(
        configured && configured->source() == image->source(),
        "Equivalent glyphs must share their image source"
    );
    require(
        configured->symbolConfiguration()->pointSize == 17 && !image->symbolConfiguration()->pointSize,
        "Resolving the same glyph discarded explicit size or modified the default configuration"
    );
    require(
        Image::systemNamed("checkmark", explicitSize) == configured,
        "Repeated symbol lookup lost its cached image"
    );
    require(!Image::systemNamed("not.a.symbol"), "An unknown symbol produced an image");
    // A badge extends the alignment rect past the content bounds; UIKit's box covers both
    // (122 x 138 points, baseline 41.667, at 100 points).
    const auto badge = Image::systemNamed("doc.badge.plus", ImageSymbolConfiguration::withPointSize(100));
    require(
        badge && badge->pixelSize() == ipr::Size{366, 414} &&
            near(badge->baselineOffsetFromBottom() * 3, 125),
        "A badge symbol's box differs from UIKit"
    );
    require(
        !Image::systemNamed("checkmark", ImageSymbolConfiguration::withPointSize(0)),
        "A zero point size was accepted"
    );
    require(
        image->renderingMode() == ImageRenderingMode::Automatic && image->rendersAsTemplate(),
        "Symbols must render as templates"
    );
    const auto large = image->applyingSymbolConfiguration(ImageSymbolConfiguration::withPointSize(34));
    require(
        large && large->symbolConfiguration()->pointSize == 34 &&
            large->size().width > image->size().width * 1.8,
        "Applying a point size did not resolve a larger symbol"
    );
    const auto bold =
        large->applyingSymbolConfiguration(ImageSymbolConfiguration::withWeight(ImageSymbolWeight::Bold));
    require(
        bold->symbolConfiguration()->pointSize == 34 &&
            bold->symbolConfiguration()->weight == ImageSymbolWeight::Bold,
        "Applying a weight dropped the point size"
    );
    require(
        image->withConfiguration(ImageSymbolConfiguration::withDisplayScale(2))->scale() == 2,
        "The display scale was not applied"
    );
    const auto red = image->withTintColor({1, 0, 0, 1});
    require(
        red->isSymbolImage() && red->renderingMode() == ImageRenderingMode::AlwaysOriginal &&
            !red->rendersAsTemplate(),
        "A tinted symbol must draw as it is"
    );
    require(
        red->withConfiguration(ImageSymbolConfiguration::withPointSize(20))->source() != red->source(),
        "Tinted symbols did not resolve again"
    );
    const auto pixels = pixelsOf(red);
    bool sawColor = false;
    for (size_t index = 0; index < pixels.size(); index += 4) {
        require(pixels[index] == 0 && pixels[index + 1] == 0, "A red tint wrote blue or green");
        sawColor = sawColor || (pixels[index + 2] == 255 && pixels[index + 3] == 255);
    }
    require(sawColor, "A tinted symbol has no fully covered pixel");
    auto view = std::make_shared<ImageView>(image);
    view->setTintColor(Color{0, 0, 1, 1});
    require(!view->layer()->content(), "ImageView drew a symbol into empty bounds");
    view->setFrame({0, 0, image->size().width, image->size().height});
    require(view->image() == image && view->layer()->content(), "ImageView lost its symbol image");
}

// A synthetic glyph with exact pixels: a 0.5 x 0.5 square at (0.25, 0.25) of a 1 x 1 box, with
// a clear layer punching a hole into it.
void syntheticGlyphs() {
    using testing::archiveGlyph;
    using testing::archiveRectangle;
    const auto bundle = ResourceBundle::fromData(
        testing::writeArchive({
            archiveGlyph(
                "square",
                4,
                2,
                {1, 1, 0.25f, 0.25f, 0.5f, 0.5f, 0.25f},
                {archiveRectangle(0, 0, 0.5f, 0.5f), archiveRectangle(0.125f, 0.125f, 0.25f, 0.25f, 1)}
            ),
            archiveGlyph("weights", 1, 2, {1, 1, 0, 0, 1, 1, 0}, {archiveRectangle(0, 0, 1, 1)}),
            archiveGlyph("weights", 9, 2, {2, 1, 0, 0, 2, 1, 0}, {archiveRectangle(0, 0, 2, 1)}),
            archiveGlyph("ties", 3, 2, {1, 1, 0, 0, 1, 1, 0}, {archiveRectangle(0, 0, 1, 1)}),
            archiveGlyph("ties", 5, 2, {2, 1, 0, 0, 2, 1, 0}, {archiveRectangle(0, 0, 2, 1)}),
        })
    );
    require(bundle != nullptr, "The synthetic glyph archive was rejected");
    const auto configuration = [](ImageSymbolWeight weight) {
        auto result = ImageSymbolConfiguration::withPointSize(8, weight);
        result.displayScale = 1;
        return result;
    };
    const auto square = Image::named("square", *bundle, configuration(ImageSymbolWeight::Regular));
    require(square && square->pixelSize() == ipr::Size{8, 8}, "The synthetic glyph box is wrong");
    // Origin 2 pixels plus 0.25 x 8 = 2 pixels of baseline offset.
    require(near(square->baselineOffsetFromBottom(), 4), "The synthetic glyph baseline is wrong");
    const auto pixels = pixelsOf(square);
    for (size_t row = 0; row < 8; ++row) {
        for (size_t column = 0; column < 8; ++column) {
            // Rows are top-down; glyph y is up. The square covers x, y in [2, 6); the hole [3, 5).
            const size_t y = 7 - row;
            const bool inSquare = column >= 2 && column < 6 && y >= 2 && y < 6;
            const bool inHole = column >= 3 && column < 5 && y >= 3 && y < 5;
            require(
                pixels[(row * 8 + column) * 4 + 3] == (inSquare && !inHole ? 255 : 0),
                "Synthetic glyph coverage is wrong at " + std::to_string(column) + ", " + std::to_string(row)
            );
        }
    }
    const auto widthOf = [&](const char *name, ImageSymbolWeight weight) {
        return Image::named(name, *bundle, configuration(weight))->pixelSize().width;
    };
    require(
        widthOf("weights", ImageSymbolWeight::Regular) == 8,
        "Regular did not select the nearer ultra light variant"
    );
    require(
        widthOf("weights", ImageSymbolWeight::Heavy) == 16, "Heavy did not select the nearer black variant"
    );
    require(
        widthOf("ties", ImageSymbolWeight::Regular) == 16,
        "An equidistant weight did not select the heavier variant"
    );
    require(
        !Image::named("square", *bundle, ImageSymbolConfiguration::withScale(ImageSymbolScale::Large)),
        "A missing size class resolved to another size class"
    );
}
} // namespace

int main() {
    try {
        syntheticGlyphs();
        if (UIUI_TESTS_EXPECT_SYSTEM_RESOURCES) {
            matchesUIKitMetrics();
            systemSymbols();
        } else {
            require(!Image::systemNamed("checkmark"), "A system symbol resolved with the resources excluded");
        }
        std::cout << "Symbol image tests passed\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
