//
//  Created by ktiays on 2026/10/5.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Scene/ImageContent.h"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace uiui::detail {
// One ramp of a scroll pocket's mask image: `startValue` up to `start`, `endValue` from `end`, eased
// between them with kCAMediaTimingFunctionEaseInEaseOut. Positions are fractions of the image's length.
struct PocketMaskGradient {
    double start = 0;
    double startValue = 1;
    double end = 1;
    double endValue = 1;

    bool operator==(const PocketMaskGradient &) const = default;
};

enum class PocketMaskImageFormat {
    // 8-bit gray and alpha, premultiplied (kCGImageAlphaPremultipliedLast), both the ramp's value.
    GrayAlpha,
    // 32-bit little endian XRGB (kCGBitmapByteOrder32Little | kCGImageAlphaNoneSkipFirst): bytes
    // B = 0, G = the fill ramp, R = the blur ramp, X = 255.
    BlurAndFill,
};

// The pixels of a pocket mask image, exactly as UIKit's data provider supplies them.
struct PocketMaskImage {
    size_t width = 0;
    size_t height = 0;
    PocketMaskImageFormat format = PocketMaskImageFormat::GrayAlpha;
    std::vector<uint8_t> bytes;
};

float pocketMaskImageEasing(float input);

// UIKit's mask images are `Int(displayScale) << 7` pixels long whatever the pocket's length; a degenerate
// display scale (below one or not finite) is taken as 1.
size_t pocketMaskImageLength(double displayScale);

// The gradient a pocket's mask descriptor yields for the top edge: the descriptor's first value down to
// its start fraction, easing to its last value at the bottom.
PocketMaskGradient topEdgeGradient(double startFraction, double startValue, double endValue);

// A thin film's blur: full strength below the system item (the status bar), ramping over at most
// thinFilmBlurRampMaxHeight (64) above the pocket's bottom to thinFilmBlurAmountAtBottomWithGlass (0.25),
// or thinFilmBlurAmountAtBottomWithFloating (0.4) over floating elements.
PocketMaskGradient
thinFilmBlurGradient(double systemItemLength, double pocketLength, double floatingElementsLength);

// A thin film's blur fill: one over the whole pocket.
PocketMaskGradient thinFilmFillGradient();

// The glass/statusBar pocket: one down to a fifth of the pocket, easing to zero.
PocketMaskGradient statusBarGradient();

// The soft pocket's blur, fill and replay: one down to the gradient's start, the system item plus
// softPocketGradientStartFractionOfBarHeight (0) of the bar, or the last floating element's length plus
// softPocketGradientStartOffsetFromLastFloatingElement (-60), easing to zero over softPocketGradientHeight
// (120) below it.
PocketMaskGradient softGradient(
    double systemItemLength,
    double barLength,
    double floatingElementsLength,
    std::optional<double> lastFloatingElementMinLength
);

// One ramp as gray and alpha, `length` pixels along the vertical axis (1 x length) or the horizontal one
// (length x 1).
PocketMaskImage createPocketMaskImage(size_t length, bool vertical, PocketMaskGradient gradient);

// The blur ramp in R and the fill ramp in G.
PocketMaskImage createPocketBlurAndFillMaskImage(
    size_t length, bool vertical, PocketMaskGradient blur, PocketMaskGradient fill
);

// The channel of a pocket mask image that a mask layer carries as its alpha (the variable blur reads
// a mask's alpha).
enum class PocketMaskChannel {
    // The ramp of a gray and alpha image, or the blur ramp (R) of a blur-and-fill image.
    Blur,
    // The fill ramp (G) of a blur-and-fill image.
    Fill,
};

// The image as a mask layer's content: white, premultiplied, with the channel's bytes as alpha.
std::shared_ptr<ipr::ImageContent> pocketMaskContent(const PocketMaskImage &image, PocketMaskChannel channel);
} // namespace uiui::detail
