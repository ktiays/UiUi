//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include <optional>

namespace uiui {
// Symbol stroke weights, as UIImage.SymbolWeight.
enum class ImageSymbolWeight {
    Unspecified,
    UltraLight,
    Thin,
    Light,
    Regular,
    Medium,
    Semibold,
    Bold,
    Heavy,
    Black
};

// Symbol size classes relative to the point size, as UIImage.SymbolScale. Default and
// Unspecified both resolve to Medium; only Unspecified leaves a configuration's value unset.
enum class ImageSymbolScale { Default, Unspecified, Small, Medium, Large };

// Resolution parameters shared by every image lookup. The display scale is carried directly
// (a view's trait collection supplies the host's); unset, it resolves to 3.
struct ImageConfiguration {
    std::optional<double> displayScale;

    bool operator==(const ImageConfiguration &) const = default;
};

// A symbol image's point size, weight and scale. Unset values resolve to 17 points (the body
// size), Regular and Medium.
struct ImageSymbolConfiguration : ImageConfiguration {
    std::optional<double> pointSize;
    ImageSymbolWeight weight = ImageSymbolWeight::Unspecified;
    ImageSymbolScale scale = ImageSymbolScale::Unspecified;

    static ImageSymbolConfiguration withPointSize(
        double pointSize,
        ImageSymbolWeight weight = ImageSymbolWeight::Unspecified,
        ImageSymbolScale scale = ImageSymbolScale::Unspecified
    );

    static ImageSymbolConfiguration withWeight(ImageSymbolWeight weight);

    static ImageSymbolConfiguration withScale(ImageSymbolScale scale);

    static ImageSymbolConfiguration withDisplayScale(double displayScale);

    // Values specified in `other` replace this configuration's values.
    ImageSymbolConfiguration applying(const ImageSymbolConfiguration &other) const;

    bool operator==(const ImageSymbolConfiguration &) const = default;
};
} // namespace uiui
