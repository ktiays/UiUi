//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Application/WindowScene.h"
#include "UiUi/Views/Label/Label.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace uiui;

namespace {
void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void near(double value, double expected, const char *message, double tolerance = 0.001) {
    require(std::abs(value - expected) <= tolerance, message);
}

TraitCollection category(ContentSizeCategory value) {
    TraitCollection traits;
    traits.preferredContentSizeCategory = value;
    return traits;
}

void fonts() {
    const auto body = Font::preferredFont(FontTextStyle::Body);
    require(body.pointSize() == 17 && body.weight() == FontWeight::Regular, "Body must be 17-point regular");
    require(body.textStyle() == FontTextStyle::Body, "A preferred font must keep its text style");
    const auto headline = Font::preferredFont(FontTextStyle::Headline);
    require(headline.weight() == FontWeight::Semibold, "Headline must be semibold");
    near(
        Font::preferredFont(FontTextStyle::Body, category(ContentSizeCategory::ExtraExtraExtraLarge))
            .pointSize(),
        23,
        "Body at XXXL"
    );
    near(
        Font::preferredFont(
            FontTextStyle::Body, category(ContentSizeCategory::AccessibilityExtraExtraExtraLarge)
        )
            .pointSize(),
        53,
        "Body at the largest accessibility size"
    );
    require(Font() == Font::systemFont(17), "The default font is the 17-point system font");
    require(!Font::systemFont(17).textStyle(), "A system font has no text style");

    const auto adjusted = body.fontAdjustedForContentSizeCategory(category(ContentSizeCategory::ExtraSmall));
    near(adjusted.pointSize(), 14, "A preferred font must follow the category");
    const auto boldBody = body.withWeight(FontWeight::Bold);
    require(
        boldBody.fontAdjustedForContentSizeCategory(category(ContentSizeCategory::ExtraLarge)).weight() ==
            FontWeight::Bold,
        "Adjusting a preferred font must keep its weight"
    );

    const FontMetrics metrics(FontTextStyle::Body);
    near(metrics.scaledValue(17), 17, "Large must not scale");
    auto xxxl = category(ContentSizeCategory::ExtraExtraExtraLarge);
    xxxl.displayScale = 3;
    // Values follow the body's line spacing (29 / 22) and round to the pixel.
    near(metrics.scaledValue(34, xxxl), 134.0 / 3, "Values scale with the style's line spacing");
    auto small = category(ContentSizeCategory::ExtraSmall);
    small.displayScale = 3;
    near(metrics.scaledValue(17, small), 44.0 / 3, "Body at XS scales 17 to 14.667");
    near(metrics.scaledValue(44, small), 38, "Body at XS scales 44 to 38");
    const auto custom = Font::systemFont(20, FontWeight::Medium);
    const auto scaled = metrics.scaledFont(custom, category(ContentSizeCategory::ExtraExtraExtraLarge), 24);
    near(scaled.pointSize(), 24, "A scaled font must respect its maximum");
    require(
        scaled.weight() == FontWeight::Medium && scaled.textStyle() == FontTextStyle::Body,
        "Scaling lost the font"
    );
    near(
        scaled.fontAdjustedForContentSizeCategory(category(ContentSizeCategory::ExtraSmall)).pointSize(),
        17,
        "A scaled font must scale again from its base size, to a whole point"
    );
    near(metrics.scaledFont(Font::systemFont(17), small).pointSize(), 15, "System 17 at XS scales to 15");

    // Text style line spacing: lineHeight excludes the leading that makes up the spacing.
    near(body.lineHeight() + body.leading(), 22, "Body lines are 22 points apart");
    near(
        Font::preferredFont(FontTextStyle::Caption2).lineHeight() +
            Font::preferredFont(FontTextStyle::Caption2).leading(),
        13,
        "Caption 2 lines are 13 points apart"
    );
    require(Font::boldSystemFont(17).weight() == FontWeight::Semibold, "The bold system font is semibold");
    TraitCollection bold;
    bold.legibilityWeight = LegibilityWeight::Bold;
    require(
        Font::preferredFont(FontTextStyle::Body, bold).weight() == FontWeight::Semibold,
        "Bold Text steps body up"
    );
    require(
        Font::preferredFont(FontTextStyle::Headline, bold).weight() == FontWeight::Heavy,
        "Bold Text steps headline up"
    );
    require(
        custom.fontAdjustedForContentSizeCategory(category(ContentSizeCategory::ExtraSmall)) == custom,
        "Fixed fonts stay"
    );
}

void stringLayout() {
    TextAttributes red;
    red.foregroundColor = Color::systemRed();
    AttributedString string("Plain ", {});
    string.append("red", red);
    TraitCollection dark;
    dark.userInterfaceStyle = UserInterfaceStyle::Dark;
    const auto light = StringLayout::create(string, {});
    const auto darkLayout = StringLayout::create(string, dark);
    require(light && darkLayout && light->lines().size() == 1, "A string must lay out on one line");
    const auto lightImage = light->image({120, 30}, 2);
    require(
        lightImage && lightImage->size() == ipr::Size{120, 30} && lightImage->scale() == 2,
        "String image geometry"
    );
    near(
        light->size().height, Font().lineHeight(), "A line of the default font is one line height tall", 0.01
    );
}

// UILabel's natural alignment follows the application's default writing direction (left to right
// for this unlocalized executable), not each paragraph's direction; the Arabic and Hebrew
// paragraphs keep their right-to-left order and start at the left edge. Explicit right alignment
// still moves them to the right edge.
void naturalAlignment() {
    typeset::LayoutConstraints constraints;
    constraints.size = {300, 1000};
    const AttributedString bidirectional("مرحبا بالعالم\nשלום עולם · 123", {});
    const auto natural = StringLayout::create(bidirectional, {}, constraints);
    require(natural && natural->lines().size() == 2, "The bidirectional sample lays out on two lines");
    for (const auto &line : natural->lines()) {
        require(
            line.baseline.x == 0 && line.width < 200, "A natural right-to-left line starts at the left edge"
        );
    }
    TextAttributes right;
    right.paragraphStyle = typeset::ParagraphStyle{};
    right.paragraphStyle->alignment = TextAlignment::Right;
    const auto aligned = StringLayout::create(AttributedString("مرحبا بالعالم", right), {}, constraints);
    require(
        aligned && aligned->lines()[0].baseline.x > 100, "Right alignment moves the line to the right edge"
    );
}

// A text image draws nothing when it is made and only the pixels asked for later: a canvas far
// larger than any one bitmap still has an image, and each region is drawn alone, on the thread that
// made the layout.
void textImageRegions() {
    std::string text;
    for (int line = 0; line < 900; ++line) {
        text += "第" + std::to_string(line) + "行 👩‍💻 e\u0301\n";
    }
    typeset::LayoutConstraints constraints;
    constraints.size = {300, 1000000};
    const auto layout = StringLayout::create(AttributedString(text, {}), {}, constraints);
    require(layout && layout->size().height > 18000, "The tall text did not lay out");
    const ipr::Size canvas{300, std::ceil(layout->size().height)};
    const auto image = layout->image(canvas, 3);
    require(image != nullptr, "A canvas larger than one bitmap has no image");
    const auto &source = *image->source();
    const auto pixelSize = source.pixelSize();
    require(
        pixelSize.width == 900 && pixelSize.height == std::ceil(canvas.height * 3), "Text image pixel size"
    );
    std::vector<uint8_t> pixels;
    require(
        !source.rasterize(size_t(pixelSize.width), size_t(pixelSize.height), pixelSize, pixels),
        "The whole canvas fit one bitmap"
    );
    for (const double y : {0.0, std::floor(pixelSize.height / 2), pixelSize.height - 1800}) {
        require(source.rasterizeRegion({0, y, 900, 1800}, pixels), "A region of the tall text was not drawn");
        require(pixels.size() == size_t(900 * 1800 * 4), "A region's bitmap is not the region's size");
        bool inked = false;
        for (size_t index = 3; index < pixels.size() && !inked; index += 4) {
            inked = pixels[index] != 0;
        }
        require(inked, "A region of the tall text is empty");
    }
    require(
        !source.rasterizeRegion({0, pixelSize.height - 10, 900, 20}, pixels),
        "A region past the canvas was drawn"
    );
    bool drawn = true;
    std::thread worker([&] {
        std::vector<uint8_t> other;
        drawn = source.rasterizeRegion({0, 0, 900, 30}, other);
    });
    worker.join();
    require(!drawn, "A region was drawn on another thread than the layout's");
}

struct Hierarchy {
    std::shared_ptr<WindowScene> scene = std::make_shared<WindowScene>();
    std::shared_ptr<Window> window = std::make_shared<Window>();

    Hierarchy() {
        scene->setBounds({0, 0, 400, 400});
        TraitCollection traits;
        traits.displayScale = 3;
        traits.userInterfaceStyle = UserInterfaceStyle::Light;
        scene->setTraitCollection(traits);
        scene->addWindow(window);
        window->setFrame({0, 0, 400, 400});
        window->makeKeyAndVisible();
    }
};

void label() {
    Hierarchy hierarchy;
    auto label = std::make_shared<Label>();
    require(!label->isUserInteractionEnabled(), "Labels ignore touches by default");
    require(
        label->numberOfLines() == 1 && label->lineBreakMode() == LineBreakMode::TruncatingTail,
        "Label defaults"
    );
    require(label->sizeThatFits({100, 100}) == ipr::Size{0, 0}, "An empty label has no size");
    hierarchy.window->addSubview(label);
    label->setText("A label with enough words to wrap onto several lines");
    const auto single = label->sizeThatFits({100, 100});
    require(single.width > 100, "A single-line label reports its full width");
    near(
        single.height, std::ceil(Font().lineHeight() * 3) / 3, "A single line is one line height, rounded up"
    );
    near(std::round(single.width * 3), single.width * 3, "Sizes are whole pixels");
    label->setNumberOfLines(0);
    const auto wrapped = label->sizeThatFits({100, 1000});
    require(
        wrapped.width <= 100 && wrapped.height > single.height * 2, "A multi-line label wraps at the width"
    );
    label->setNumberOfLines(2);
    const auto two = label->sizeThatFits({100, 1000});
    near(two.height, std::ceil(Font().lineHeight() * 2 * 3) / 3, "Two lines", 0.34);
    const auto rect = label->textRectForBounds({10, 20, 100, 200}, 2);
    require(
        rect.origin == ipr::Point{10, 20} && rect.size.height == two.height, "Text rect at the bounds origin"
    );

    // Drawing: vertically centered text in the layer's content.
    label->setFrame({0, 0, 100, 120});
    hierarchy.window->layoutIfNeeded();
    const auto content = label->layer()->content();
    require(content != nullptr, "A label draws its text into its layer");
    near(
        label->firstBaselineOffsetFromTop(),
        std::round(Font().ascender() * 3) / 3,
        "The first baseline is on a pixel"
    );
    hierarchy.window->layoutIfNeeded();
    require(label->layer()->content() == content, "An unchanged label must not draw again");

    // Dynamic colors and traits.
    TraitCollection dark;
    dark.displayScale = 3;
    dark.userInterfaceStyle = UserInterfaceStyle::Dark;
    hierarchy.scene->setTraitCollection(dark);
    hierarchy.window->layoutIfNeeded();
    require(label->layer()->content() != content, "The label must draw again for a new appearance");

    auto dynamic = std::make_shared<Label>();
    dynamic->setFont(Font::preferredFont(FontTextStyle::Body));
    dynamic->setAdjustsFontForContentSizeCategory(true);
    hierarchy.window->addSubview(dynamic);
    auto larger = dark;
    larger.preferredContentSizeCategory = ContentSizeCategory::AccessibilityMedium;
    hierarchy.scene->setTraitCollection(larger);
    near(dynamic->font().pointSize(), 28, "The font must follow the content size category");
    auto fixed = std::make_shared<Label>();
    fixed->setFont(Font::preferredFont(FontTextStyle::Body));
    hierarchy.window->addSubview(fixed);
    near(fixed->font().pointSize(), 17, "Without adjusting, the font keeps its size");

    // Shrinking to fit.
    auto shrinking = std::make_shared<Label>();
    shrinking->setText("Shrink this text to fit");
    shrinking->setAdjustsFontSizeToFitWidth(true);
    shrinking->setMinimumScaleFactor(0.5);
    shrinking->setFrame({0, 0, 120, 30});
    hierarchy.window->addSubview(shrinking);
    hierarchy.window->layoutIfNeeded();
    require(shrinking->layer()->content() != nullptr, "A shrinking label draws");
    require(shrinking->lastBaselineOffsetFromTop() > 0, "A shrinking label has a baseline");

    // Two body lines: two line heights and one leading.
    auto paragraph = std::make_shared<Label>();
    paragraph->setFont(Font::preferredFont(FontTextStyle::Body));
    paragraph->setNumberOfLines(0);
    paragraph->setText("First line\nSecond line");
    hierarchy.window->addSubview(paragraph);
    const auto body = Font::preferredFont(FontTextStyle::Body);
    near(
        paragraph->sizeThatFits({300, 0}).height,
        std::ceil((2 * body.lineHeight() + body.leading()) * 3) / 3,
        "Lines are one leading apart and the last adds none"
    );
    paragraph->setText("Trailing newline\n");
    near(
        paragraph->sizeThatFits({300, 0}).height,
        std::ceil((2 * body.lineHeight() + body.leading()) * 3) / 3,
        "A trailing newline adds a line"
    );

    AttributedString attributed("Bold", TextAttributes{Font::boldSystemFont(20)});
    attributed.append(" plain");
    label->setAttributedText(attributed);
    require(label->text() == "Bold plain", "Attributed text sets the plain text");
    label->setText("Plain");
    require(!label->attributedText(), "Plain text replaces attributed text");
}
} // namespace

int main() {
    try {
        if (!typeset::TextLayout::isSupported()) {
            std::cout << "Text tests skipped: no platform typesetter\n";
            return 0;
        }
        fonts();
        stringLayout();
        naturalAlignment();
        textImageRegions();
        label();
        std::cout << "Text tests passed\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
