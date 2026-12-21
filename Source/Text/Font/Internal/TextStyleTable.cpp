//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Text/Font/Internal/TextStyleTable.h"
#include <array>

namespace uiui::detail::font {
namespace {
constexpr size_t categoryCount = 12;

struct Metrics {
    double pointSize;
    double lineSpacing;
};

struct StyleRow {
    FontWeight weight;
    std::array<Metrics, categoryCount> metrics;
};

// Point size and line spacing per Dynamic Type category (ExtraSmall through AccessibilityExtraExtraExtraLarge).
const StyleRow &row(FontTextStyle style) {
    static const StyleRow extraLargeTitle{
        FontWeight::Bold,
        {{{33, 39},
          {34, 40},
          {35, 41},
          {36, 42},
          {38, 44},
          {40, 46},
          {42, 48},
          {44, 50},
          {46, 52},
          {48, 54},
          {50, 56},
          {52, 58}}}
    };
    static const StyleRow extraLargeTitle2{
        FontWeight::Bold,
        {{{25, 31},
          {26, 32},
          {27, 33},
          {28, 34},
          {30, 36},
          {32, 38},
          {34, 40},
          {36, 42},
          {38, 44},
          {40, 46},
          {42, 48},
          {44, 50}}}
    };
    static const StyleRow largeTitle{
        FontWeight::Regular,
        {{{31, 38},
          {32, 39},
          {33, 40},
          {34, 41},
          {36, 43},
          {38, 46},
          {40, 48},
          {44, 52},
          {48, 57},
          {52, 61},
          {56, 66},
          {60, 70}}}
    };
    static const StyleRow title1{
        FontWeight::Regular,
        {{{25, 31},
          {26, 32},
          {27, 33},
          {28, 34},
          {30, 36},
          {32, 38},
          {34, 41},
          {38, 46},
          {43, 51},
          {48, 57},
          {53, 61},
          {58, 68}}}
    };
    static const StyleRow title2{
        FontWeight::Regular,
        {{{19, 24},
          {20, 25},
          {21, 26},
          {22, 28},
          {24, 30},
          {26, 32},
          {28, 34},
          {34, 41},
          {39, 47},
          {44, 52},
          {50, 59},
          {56, 66}}}
    };
    static const StyleRow title3{
        FontWeight::Regular,
        {{{17, 22},
          {18, 23},
          {19, 24},
          {20, 25},
          {22, 28},
          {24, 30},
          {26, 32},
          {31, 38},
          {37, 44},
          {43, 51},
          {49, 58},
          {55, 65}}}
    };
    static const StyleRow headline{
        FontWeight::Semibold,
        {{{14, 19},
          {15, 20},
          {16, 21},
          {17, 22},
          {19, 24},
          {21, 26},
          {23, 29},
          {28, 34},
          {33, 40},
          {40, 48},
          {47, 56},
          {53, 62}}}
    };
    static const StyleRow subheadline{
        FontWeight::Regular,
        {{{12, 16},
          {13, 18},
          {14, 19},
          {15, 20},
          {17, 22},
          {19, 24},
          {21, 26},
          {25, 31},
          {30, 36},
          {36, 43},
          {42, 50},
          {49, 58}}}
    };
    static const StyleRow body{
        FontWeight::Regular,
        {{{14, 19},
          {15, 20},
          {16, 21},
          {17, 22},
          {19, 24},
          {21, 26},
          {23, 29},
          {28, 34},
          {33, 40},
          {40, 48},
          {47, 56},
          {53, 62}}}
    };
    static const StyleRow callout{
        FontWeight::Regular,
        {{{13, 18},
          {14, 19},
          {15, 20},
          {16, 21},
          {18, 23},
          {20, 25},
          {22, 28},
          {26, 32},
          {32, 39},
          {38, 46},
          {44, 52},
          {51, 60}}}
    };
    static const StyleRow footnote{
        FontWeight::Regular,
        {{{12, 16},
          {12, 16},
          {12, 16},
          {13, 18},
          {15, 20},
          {17, 22},
          {19, 24},
          {23, 29},
          {27, 33},
          {33, 40},
          {38, 46},
          {44, 52}}}
    };
    static const StyleRow caption1{
        FontWeight::Regular,
        {{{11, 13},
          {11, 13},
          {11, 13},
          {12, 16},
          {14, 19},
          {16, 21},
          {18, 23},
          {22, 27},
          {26, 32},
          {32, 39},
          {37, 44},
          {43, 51}}}
    };
    static const StyleRow caption2{
        FontWeight::Regular,
        {{{11, 13},
          {11, 13},
          {11, 13},
          {11, 13},
          {13, 18},
          {15, 20},
          {17, 22},
          {20, 25},
          {24, 29},
          {29, 35},
          {34, 41},
          {40, 48}}}
    };
    switch (style) {
        case FontTextStyle::ExtraLargeTitle:
            return extraLargeTitle;
        case FontTextStyle::ExtraLargeTitle2:
            return extraLargeTitle2;
        case FontTextStyle::LargeTitle:
            return largeTitle;
        case FontTextStyle::Title1:
            return title1;
        case FontTextStyle::Title2:
            return title2;
        case FontTextStyle::Title3:
            return title3;
        case FontTextStyle::Headline:
            return headline;
        case FontTextStyle::Subheadline:
            return subheadline;
        case FontTextStyle::Body:
            return body;
        case FontTextStyle::Callout:
            return callout;
        case FontTextStyle::Footnote:
            return footnote;
        case FontTextStyle::Caption1:
            return caption1;
        case FontTextStyle::Caption2:
            return caption2;
    }
    return body;
}
} // namespace

TextStyleFont textStyleFont(FontTextStyle style, ContentSizeCategory category) {
    const auto &entry = row(style);
    const size_t index = category == ContentSizeCategory::Unspecified
                             ? static_cast<size_t>(ContentSizeCategory::Large) - 1
                             : static_cast<size_t>(category) - 1;
    return {entry.metrics[index].pointSize, entry.metrics[index].lineSpacing, entry.weight};
}
} // namespace uiui::detail::font
