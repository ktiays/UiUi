//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Typeset/TextLayout.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <string>
#include <vector>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>

using namespace typeset;

namespace {
void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

TextAttributes attributes(double size, Color color = {0, 0, 0, 1}) {
    TextAttributes result;
    result.font = Font::system(size);
    result.foregroundColor = color;
    return result;
}

void fonts() {
    const auto body = Font::system(17);
    require(
        body.pointSize() == 17 && body.weight() == FontWeight::Regular, "System font lost its description"
    );
    require(body.ascender() > 0 && body.descender() < 0, "Font metrics have the wrong signs");
    require(
        std::abs(body.lineHeight() - (body.ascender() - body.descender() + body.leading())) < 1e-9,
        "Line height is not ascender - descender + leading"
    );
    const auto bold = body.withWeight(FontWeight::Bold);
    require(bold.weight() == FontWeight::Bold && !(bold == body), "Weight did not select another face");
    require(
        body.withSize(34).pointSize() == 34 && body.withSize(34).weight() == FontWeight::Regular,
        "Resize lost weight"
    );
    require(Font() == Font::system(17), "The default font is not the 17-point system font");
    require(!Font::named("NoSuchFont-Regular", 12), "An unknown face was substituted");
#if defined(_WIN32)
    const char *namedFamily = "Arial";
#else
    const char *namedFamily = "Helvetica";
#endif
    const auto named = Font::named(namedFamily, 12);
    require(
        named && named->familyName() == namedFamily && named->pointSize() == 12, "A named face was not found"
    );
    require(named->withItalic().isItalic(), "Italic face missing");
    bool rejected = false;
    try {
        Font::system(-1);
    } catch (const std::invalid_argument &) {
        rejected = true;
    }
    require(rejected, "A negative font size was accepted");
}

void layout() {
    auto empty = TextLayout::create({});
    require(empty && empty->lines().empty() && empty->size() == Size{}, "Empty layout invalid");
    require(!empty->hitTest({0, 0}), "Empty layout has a hit");
    const auto style = attributes(24, {1, 0, 0, 0.5});
    LayoutConstraints constraints{{180, 160}};
    auto multilingual =
        TextLayout::create({"Hello 世界 👩‍💻\nمرحبا بالعالم", style}, constraints);
    require(multilingual && multilingual->lines().size() >= 2, "Multilingual line layout failed");
    require(
        multilingual->lines()[1].baseline.y > multilingual->lines()[0].baseline.y,
        "Baselines are not top-down"
    );
    const auto first = multilingual->rasterize({180, 160}, 1);
    const auto second = multilingual->rasterize({180, 160}, 2);
    require(
        second && second->width() == 360 && second->height() == 320 && second->scale() == 2, "Scale ignored"
    );
    const auto &data = first->pixels();
    size_t inked = 0;
    size_t top = 160;
    size_t bottom = 0;
    for (size_t i = 0; i < data.size(); i += 4) {
        if (data[i + 3]) {
            ++inked;
            top = std::min(top, i / 4 / 180);
            bottom = std::max(bottom, i / 4 / 180);
        }
        require(
            data[i] <= data[i + 3] && data[i + 1] <= data[i + 3] && data[i + 2] <= data[i + 3],
            "Pixels are not premultiplied"
        );
    }
    require(inked > 100 && top < 24 && bottom < 150, "Text missing or vertically inverted");
    require(
        data == multilingual->rasterize({180, 160}, 1)->pixels(), "Repeated rasterization changed pixels"
    );

    auto latin = TextLayout::create({"Hello", style}, constraints);
    const auto latinPixels = latin->rasterize({180, 160}, 1)->pixels();
    for (size_t i = 0; i < latinPixels.size(); i += 4) {
        require(
            latinPixels[i] == 0 && latinPixels[i + 1] == 0 && latinPixels[i + 3] <= 128,
            "sRGB BGRA channel order or alpha incorrect"
        );
    }
    auto caret = latin->caretOffsets(0, 2);
    require(caret && caret->primary > 0, "Caret query failed");
    auto hit = latin->hitTest({caret->primary, latin->lines()[0].baseline.y});
    require(hit && hit->utf16Offset == 2 && hit->isInside, "Caret/hit-test round trip failed");
    auto emoji = TextLayout::create({"A\U0001F469\u200D\U0001F4BBe\u0301Z", style}, constraints);
    require(emoji && emoji->utf16Length() == 9, "UTF-16 length is wrong");
    require(!emoji->caretOffsets(0, 2) && !emoji->caretOffsets(0, 7), "Caret splits a composed character");

    const std::string words = "one two three four five six seven eight";
    auto wrapped = TextLayout::create({words, style}, {{80, 300}});
    require(wrapped && wrapped->lines().size() > 2 && !wrapped->isOverflowing(), "Wrapping failed");
    auto clipped = TextLayout::create({words, style}, {{80, 40}});
    require(
        clipped && clipped->lines().size() == 1 && clipped->isOverflowing(), "Height overflow not reported"
    );
    auto tall = TextLayout::create({words, style}, {{80, 5}});
    require(tall && tall->lines().size() == 1, "The first line must stay visible in a short area");

    // Line limits and truncation of the last visible line.
    auto tail = style;
    tail.paragraphStyle.lineBreakMode = LineBreakMode::TruncatingTail;
    auto limited = TextLayout::create({words, tail}, {{120, 1000}, 2});
    require(
        limited && limited->lines().size() == 2 && limited->isTruncated(), "Two-line tail truncation failed"
    );
    require(
        limited->lines()[1].truncated && limited->lines()[1].width <= 120, "The last line exceeds the width"
    );
    require(
        limited->lines()[1].location + limited->lines()[1].length == words.size(),
        "A truncated line must cover the rest of its paragraph"
    );
    require(
        !limited->caretOffsets(1, limited->lines()[1].location), "Truncated line exposes a misleading index"
    );
    // A last line that ends its paragraph before hidden text ends with an ellipsis under
    // tail truncation, by a line limit or by the height, and stays whole under head and middle
    // truncation. A final line break hides nothing.
    const std::string paragraphs = "Alpha\nBravo\nCharlie";
    const auto bravo = TextLayout::create({"Bravo", tail}, {});
    const double lineHeight = bravo->size().height;
    for (const LayoutConstraints limit :
         {LayoutConstraints{{120, 1000}, 2}, LayoutConstraints{{120, 2 * lineHeight + 1}}}) {
        auto marked = TextLayout::create({paragraphs, tail}, limit);
        require(
            marked && marked->lines().size() == 2 && marked->isTruncated() && marked->lines()[1].truncated &&
                marked->lines()[1].width > bravo->lines()[0].width && marked->lines()[1].location == 6 &&
                marked->lines()[1].length == 5,
            "A tail-truncated last line before hidden text has no ellipsis"
        );
        for (const auto mode : {LineBreakMode::TruncatingHead, LineBreakMode::TruncatingMiddle}) {
            auto other = style;
            other.paragraphStyle.lineBreakMode = mode;
            auto whole = TextLayout::create({paragraphs, other}, limit);
            require(
                whole && whole->lines().size() == 2 && !whole->isTruncated() && whole->isOverflowing(),
                "Head or middle truncation marked a whole last line"
            );
        }
    }
    auto ending = TextLayout::create({"Alpha\nBravo\n", tail}, {{120, 1000}, 2});
    require(ending && !ending->isTruncated(), "A final line break was taken for hidden text");
    // A last paragraph that fits its line only without the ellipsis is shortened to keep it.
    const auto pair = TextLayout::create({"Bravo bravo", tail}, {});
    const double pairWidth = pair->lines()[0].width + 1;
    auto full = TextLayout::create({"Bravo bravo\nCharlie", tail}, {{pairWidth, 1000}, 1});
    require(
        full && full->isTruncated() && full->lines()[0].truncated &&
            full->lines()[0].width <= pairWidth + 0.000001 &&
            full->lines()[0].width < pair->lines()[0].width + bravo->lines()[0].width / 5 + 1,
        "The ellipsis made the last line wider than the line"
    );
    auto single = TextLayout::create({"A long text requiring truncation", tail}, {{60, 40}, 1});
    require(
        single && single->lines().size() == 1 && single->isTruncated() && single->size().width <= 60,
        "Tail truncation failed"
    );
    auto fits = TextLayout::create({"Short", tail}, {{200, 40}, 1});
    require(fits && !fits->isTruncated() && !fits->isOverflowing(), "Fitting text was truncated");
    auto clipping = style;
    clipping.paragraphStyle.lineBreakMode = LineBreakMode::Clipping;
    auto clippedLine = TextLayout::create({words, clipping}, {{60, 40}, 1});
    require(
        clippedLine && !clippedLine->isTruncated() && clippedLine->lines()[0].width > 60 &&
            clippedLine->isOverflowing(),
        "A clipping line must run past the edge"
    );
    auto wordLine = TextLayout::create({words, style}, {{120, 40}, 1});
    require(
        wordLine && wordLine->lines()[0].width <= 120 && !wordLine->isTruncated(),
        "A wrapping line ended mid-word"
    );
    for (const auto mode : {LineBreakMode::TruncatingHead, LineBreakMode::TruncatingMiddle}) {
        auto truncating = style;
        truncating.paragraphStyle.lineBreakMode = mode;
        auto result = TextLayout::create({words, truncating}, {{100, 40}, 1});
        require(
            result && result->isTruncated() && result->lines()[0].width <= 100,
            "Head or middle truncation failed"
        );
    }

    // Alignment and direction.
    auto right = style;
    right.paragraphStyle.alignment = TextAlignment::Right;
    auto rightLayout = TextLayout::create({"Hello", right}, constraints);
    require(rightLayout && rightLayout->lines()[0].baseline.x > 100, "Right alignment failed");
    // Natural alignment follows the application's default writing direction, left to right for
    // this unlocalized test executable, not the paragraph's: a right-to-left paragraph keeps its
    // glyph order and starts at the left edge.
    auto rtl = TextLayout::create({"مرحبا", style}, constraints);
    require(rtl && rtl->lines()[0].baseline.x == 0, "Natural alignment followed the paragraph direction");
    auto rtlBase = style;
    rtlBase.paragraphStyle.baseWritingDirection = WritingDirection::RightToLeft;
    auto explicitRTL = TextLayout::create({"Hello", rtlBase}, constraints);
    require(
        explicitRTL && explicitRTL->lines()[0].baseline.x == 0,
        "Natural alignment followed an explicit paragraph direction"
    );
    auto rtlRight = style;
    rtlRight.paragraphStyle.alignment = TextAlignment::Right;
    auto rightRTL = TextLayout::create({"مرحبا", rtlRight}, constraints);
    require(rightRTL && rightRTL->lines()[0].baseline.x > 0, "Right alignment of RTL text failed");
    auto ltr = style;
    ltr.paragraphStyle.baseWritingDirection = WritingDirection::LeftToRight;
    auto explicitLTR = TextLayout::create({"مرحبا", ltr}, constraints);
    require(explicitLTR && explicitLTR->lines()[0].baseline.x == 0, "Explicit LTR direction ignored");
    auto rtlTail = tail;
    auto rtlTruncated = TextLayout::create({"مرحبا بالعالم مرحبا بالعالم", rtlTail}, {{80, 40}, 1});
    require(rtlTruncated && rtlTruncated->isTruncated(), "RTL truncation failed");

    AttributedString rich("small ", style);
    rich.append("BIG", attributes(40));
    auto richLayout = TextLayout::create(rich, constraints);
    require(richLayout && richLayout->size().height > latin->size().height, "Run attributes lost");
    const double nan = std::numeric_limits<double>::quiet_NaN();
    require(!TextLayout::create({"\xff", style}), "Invalid UTF-8 accepted");
    require(!TextLayout::create({"x", style}, {{nan, 20}}), "NaN constraint accepted");
    auto negative = style;
    negative.paragraphStyle.lineSpacing = -1;
    require(!TextLayout::create({"x", negative}), "Negative line spacing accepted");
    require(
        !latin->rasterize({180, 160}, 0) && !latin->rasterize({1e9, 1e9}, 1) &&
            !latin->rasterize({180, 160}, nan),
        "Invalid raster allocation accepted"
    );
    bool rejected = false;
    std::thread worker([&] {
        try {
            latin->rasterize({180, 160}, 1);
        } catch (const std::logic_error &) {
            rejected = true;
        }
    });
    worker.join();
    require(rejected, "Platform layout crossed its owning thread");
    auto retained = latin->rasterize({180, 160}, 1);
    latin.reset();
    require(retained->pixels() == latinPixels, "Bitmap does not outlive its layout");
}

// The pixels of `region` cut from a whole bitmap.
std::vector<uint8_t> cut(const Bitmap &bitmap, PixelRect region) {
    std::vector<uint8_t> pixels(region.width * region.height * 4);
    for (size_t row = 0; row < region.height; ++row) {
        const auto *source = bitmap.pixels().data() + ((region.y + row) * bitmap.width() + region.x) * 4;
        std::copy(source, source + region.width * 4, pixels.data() + row * region.width * 4);
    }
    return pixels;
}

int largestDifference(const std::vector<uint8_t> &a, const std::vector<uint8_t> &b) {
    if (a.size() != b.size()) {
        return 256;
    }
    int largest = 0;
    for (size_t index = 0; index < a.size(); ++index) {
        largest = std::max(largest, std::abs(int(a[index]) - int(b[index])));
    }
    return largest;
}

bool inked(const std::vector<uint8_t> &pixels) {
    for (size_t index = 3; index < pixels.size(); index += 4) {
        if (pixels[index]) {
            return true;
        }
    }
    return false;
}

// A region holds exactly the pixels of the whole canvas bitmap it is cut from, at every scale,
// for glyphs from font fallback, emoji sequences and combining marks cut by the region's edges,
// and for a canvas and offset that end inside a pixel.
void regions() {
    const auto style = attributes(19, {0.1, 0.2, 0.7, 1});
    const std::string text = "Hello 世界, 繁體中文排版 👩‍💻 👨‍👩‍👧 🇨🇳\n"
                             "e\u0301 a\u0308\u0301 n\u0303 Vie\u0323\u0302t ệ ǘ\n"
                             "مرحبا بالعالم 😀 The quick brown fox jumps over the lazy dog";
    auto layout = TextLayout::create({text, style}, {{173.4, 400}});
    require(layout && layout->lines().size() >= 3, "Region text layout failed");
    const Size canvas{173.4, 97.3};
    const Point offset{1.35, 2.6};
    for (const double scale : {1.0, 2.0, 3.0}) {
        const auto whole = layout->rasterize(canvas, scale, offset);
        const auto pixels = TextLayout::canvasPixelSize(canvas, scale);
        require(
            whole && pixels && whole->width() == pixels->width && whole->height() == pixels->height,
            "Canvas pixel size"
        );
        require(
            layout->rasterize(canvas, scale, offset, {0, 0, pixels->width, pixels->height})->pixels() ==
                whole->pixels(),
            "The whole region is not the canvas bitmap"
        );
        // Cells of odd sizes that cut through glyphs, down to the canvas's partial last pixels.
        const size_t columns[] = {0, 37, 38, 101, pixels->width};
        const size_t rows[] = {0, 13, 29, 61, pixels->height};
        size_t inkedCells = 0;
        for (size_t row = 0; row + 1 < std::size(rows); ++row) {
            for (size_t column = 0; column + 1 < std::size(columns); ++column) {
                const PixelRect region{
                    columns[column],
                    rows[row],
                    columns[column + 1] - columns[column],
                    rows[row + 1] - rows[row]
                };
                const auto part = layout->rasterize(canvas, scale, offset, region);
                require(
                    part && part->width() == region.width && part->height() == region.height &&
                        part->scale() == scale,
                    "Region geometry"
                );
                require(part->pixels() == cut(*whole, region), "A region differs from the canvas bitmap");
                inkedCells += inked(part->pixels()) ? 1 : 0;
            }
        }
        require(inkedCells > 8, "The regions cut through too little text");
        // Single pixels at the corners and on the partial last column and row.
        for (const PixelRect corner :
             {PixelRect{0, 0, 1, 1},
              PixelRect{pixels->width - 1, 0, 1, 1},
              PixelRect{0, pixels->height - 1, 1, 1},
              PixelRect{pixels->width - 1, pixels->height - 1, 1, 1}}) {
            require(
                layout->rasterize(canvas, scale, offset, corner)->pixels() == cut(*whole, corner),
                "A corner pixel differs"
            );
        }
        // Regions outside the canvas, empty, or past the bitmap limits are refused.
        require(
            !layout->rasterize(canvas, scale, offset, {pixels->width, 0, 1, 1}) &&
                !layout->rasterize(canvas, scale, offset, {0, pixels->height - 1, 1, 2}) &&
                !layout->rasterize(canvas, scale, offset, {0, 0, 0, 5}) &&
                !layout->rasterize(canvas, scale, offset, {SIZE_MAX, 0, 2, 2}),
            "An invalid region was drawn"
        );
    }
    // Marks stacked far above and below their lines, cut by regions one pixel tall on every row:
    // a region draws the lines that reach it, including through their marks. Color emoji bitmaps
    // are resampled within one level of the whole canvas's where a region cuts them; a line left
    // out would lose whole marks.
    std::string stacked;
    for (int line = 0; line < 6; ++line) {
        stacked += "a\u0302\u0302\u0302\u0302\u0302 g\u0323\u0323\u0323\u0323 \U0001F469\u200D\U0001F4BB "
                   "\u0E14\u0E34\u0E4A\n";
    }
    auto marks = TextLayout::create({stacked, style}, {{120, 1000}});
    require(marks && marks->lines().size() >= 6, "Stacked marks did not lay out");
    const Size marksCanvas{120, std::ceil(marks->size().height) + 10};
    for (const double scale : {1.0, 3.0}) {
        const auto whole = marks->rasterize(marksCanvas, scale, {0, 5});
        for (size_t row = 0; row < whole->height(); ++row) {
            const PixelRect strip{0, row, whole->width(), 1};
            require(
                largestDifference(
                    marks->rasterize(marksCanvas, scale, {0, 5}, strip)->pixels(), cut(*whole, strip)
                ) <= 1,
                "A row of stacked marks differs"
            );
        }
    }
    // A canvas far past the bitmap limits draws any region that fits them: it matches a small
    // canvas whose offset moves the text by the region's origin in whole pixels.
    std::string paragraph;
    for (int line = 0; line < 400; ++line) {
        paragraph += "第" + std::to_string(line) + "行 text 👩‍💻 e\u0301\n";
    }
    auto tall = TextLayout::create({paragraph, style}, {{300, 1000000}});
    require(tall && tall->size().height > 8000, "Tall layout failed");
    const Size tallCanvas{300, tall->size().height};
    require(!tall->rasterize(tallCanvas, 3, {}), "The tall canvas fits one bitmap");
    for (const size_t firstRow :
         {size_t(0), size_t(3 * 4000), size_t(std::floor(tall->size().height * 3)) - 600}) {
        const size_t alignedRow = firstRow / 3 * 3;
        const PixelRect region{0, alignedRow, 900, 600};
        const auto part = tall->rasterize(tallCanvas, 3, {}, region);
        const auto moved = tall->rasterize({300, 200}, 3, {0, -double(alignedRow / 3)});
        require(part && moved && part->pixels() == moved->pixels(), "A region of a tall canvas differs");
        require(inked(part->pixels()), "A region of a tall canvas is empty");
    }
    bool rejected = false;
    std::thread worker([&] {
        rejected = !tall->isCreatingThread();
        try {
            tall->rasterize(tallCanvas, 3, {}, {0, 0, 10, 10});
            rejected = false;
        } catch (const std::logic_error &) {
        }
    });
    worker.join();
    require(rejected && tall->isCreatingThread(), "A region crossed the layout's owning thread");
}
} // namespace

int main() {
    try {
        if (!TextLayout::isSupported()) {
            std::cout << "Typeset tests skipped: no platform typesetter\n";
            return 0;
        }
        fonts();
        layout();
        regions();
        std::cout << "Typeset tests passed\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
