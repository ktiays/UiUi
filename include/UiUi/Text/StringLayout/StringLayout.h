//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Images/Image.h"
#include "UiUi/Text/AttributedString/AttributedString.h"
#include "UiUi/Traits/TraitCollection.h"
#include "Typeset/TextLayout.h"
#include <memory>

namespace uiui {
// An attributed string set into lines for one trait collection, as NSStringDrawing lays out a
// string to measure or draw it: the colors are resolved with the traits and Typeset does the
// typesetting. Measurement and drawing share the lines. Immutable; drawing must run on the creating
// thread.
class StringLayout {
    public:
    // Attributes a run leaves out come from the defaults, and then from the 17-point system font and
    // the label color.
    static std::shared_ptr<const StringLayout> create(
        const AttributedString &string,
        const TraitCollection &traits,
        const typeset::LayoutConstraints &constraints = {},
        const TextAttributes &defaults = {}
    );

    ipr::Size size() const;

    const std::vector<typeset::LineMetrics> &lines() const;

    bool isTruncated() const;

    bool isOverflowing() const;

    const typeset::TextLayout &typesetLayout() const {
        return *layout_;
    }

    // The lines drawn into a transparent image of this size in points, at this scale, moved by the
    // offset. The image keeps this layout and draws only when IPR asks for its pixels: the whole
    // canvas, or for a canvas too large for IPR's shared atlas, the region its draws show. It draws
    // on the creating thread; asked on another thread, it fails.
    std::shared_ptr<const Image> image(ipr::Size canvasSize, double scale, ipr::Point offset = {}) const;

    private:
    explicit StringLayout(std::shared_ptr<const typeset::TextLayout> layout);

    std::shared_ptr<const typeset::TextLayout> layout_;
};
} // namespace uiui
