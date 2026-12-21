//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Images/ImageConfiguration.h"

namespace uiui {
ImageSymbolConfiguration
ImageSymbolConfiguration::withPointSize(double pointSize, ImageSymbolWeight weight, ImageSymbolScale scale) {
    ImageSymbolConfiguration configuration;
    configuration.pointSize = pointSize;
    configuration.weight = weight;
    configuration.scale = scale;
    return configuration;
}

ImageSymbolConfiguration ImageSymbolConfiguration::withWeight(ImageSymbolWeight weight) {
    ImageSymbolConfiguration configuration;
    configuration.weight = weight;
    return configuration;
}

ImageSymbolConfiguration ImageSymbolConfiguration::withScale(ImageSymbolScale scale) {
    ImageSymbolConfiguration configuration;
    configuration.scale = scale;
    return configuration;
}

ImageSymbolConfiguration ImageSymbolConfiguration::withDisplayScale(double displayScale) {
    ImageSymbolConfiguration configuration;
    configuration.displayScale = displayScale;
    return configuration;
}

ImageSymbolConfiguration ImageSymbolConfiguration::applying(const ImageSymbolConfiguration &other) const {
    auto result = *this;
    if (other.displayScale) {
        result.displayScale = other.displayScale;
    }
    if (other.pointSize) {
        result.pointSize = other.pointSize;
    }
    if (other.weight != ImageSymbolWeight::Unspecified) {
        result.weight = other.weight;
    }
    if (other.scale != ImageSymbolScale::Unspecified) {
        result.scale = other.scale;
    }
    return result;
}
} // namespace uiui
