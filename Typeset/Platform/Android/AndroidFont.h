//
//  Created by ktiays on 2026/11/18.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Typeset/Font.h"
#include "Typeset/Platform/Android/AndroidText.h"
#include <optional>
#include <string>

namespace typeset {

struct Font::Storage {
    std::string family;
    double pointSize = 17;
    FontWeight weight = FontWeight::Regular;
    bool italic = false;
    std::optional<double> leading;
    mutable int androidFont = -1;
    mutable std::optional<detail::android::FontMetrics> metrics;

    static int weightNumber(FontWeight value) {
        switch (value) {
            case FontWeight::UltraLight:
                return 100;
            case FontWeight::Thin:
                return 200;
            case FontWeight::Light:
                return 300;
            case FontWeight::Regular:
                return 400;
            case FontWeight::Medium:
                return 500;
            case FontWeight::Semibold:
                return 600;
            case FontWeight::Bold:
                return 700;
            case FontWeight::Heavy:
                return 800;
            case FontWeight::Black:
                return 900;
        }
        return 400;
    }

    int font() const {
        if (androidFont < 0) {
            androidFont = detail::android::fontIndex(family, pointSize, weightNumber(weight), italic);
        }
        return androidFont;
    }

    detail::android::FontMetrics fontMetrics() const {
        if (!metrics || (detail::android::isAvailable() && !metricsFromRuntime)) {
            metricsFromRuntime = detail::android::isAvailable();
            metrics = detail::android::fontMetrics(font());
        }
        return *metrics;
    }

    mutable bool metricsFromRuntime = false;
};

namespace detail {

inline const Font::Storage &androidFont(const Font &font) {
    return *static_cast<const Font::Storage *>(font.platformFont());
}

} // namespace detail

} // namespace typeset
