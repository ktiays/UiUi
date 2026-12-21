//
//  Created by ktiays on 2026/10/5.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/ScrollView/Internal/ScrollPocketMaskImage.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace uiui::detail {
namespace {
constexpr double softPocketGradientStartFractionOfBarHeight = 0.0;
constexpr double softPocketGradientStartOffsetFromLastFloatingElement = -60.0;
constexpr double softPocketGradientHeight = 120.0;
constexpr double thinFilmBlurAmountAtBottomWithGlass = 0.25;
constexpr double thinFilmBlurAmountAtBottomWithFloating = 0.4;
constexpr double thinFilmBlurRampMaxHeight = 64.0;

double evaluateCubicBezier(double x1, double y1, double x2, double y2, double x, double epsilon) {
    if (x <= 0.0) {
        return 0.0;
    }
    if (x >= 1.0) {
        return 1.0;
    }
    const double cx = 3.0 * x1;
    const double bx = 3.0 * (x2 - x1) - cx;
    const double ax = 1.0 - cx - bx;

    const auto sampleX = [&](double t) { return ((ax * t + bx) * t + cx) * t; };
    const auto sampleXDerivative = [&](double t) { return (3.0 * ax * t + 2.0 * bx) * t + cx; };

    double t = x;
    bool converged = false;
    for (int step = 0; step < 8; ++step) {
        const double error = sampleX(t) - x;
        if (std::abs(error) < epsilon) {
            converged = true;
            break;
        }
        const double slope = sampleXDerivative(t);
        if (std::abs(slope) < 1e-6) {
            break;
        }
        t -= error / slope;
    }
    if (!converged) {
        double low = 0.0;
        double high = 1.0;
        t = x;
        for (int step = 0; step < 32 && low < high; ++step) {
            const double error = sampleX(t) - x;
            if (std::abs(error) < epsilon) {
                break;
            }
            if (error < 0.0) {
                low = t;
            } else {
                high = t;
            }
            t = 0.5 * (low + high);
        }
    }

    const double cy = 3.0 * y1;
    const double by = 3.0 * (y2 - y1) - cy;
    const double ay = 1.0 - cy - by;
    return ((ay * t + by) * t + cy) * t;
}

double pocketMaskRampValue(const PocketMaskGradient &gradient, double t) {
    if (t <= gradient.start) {
        return gradient.startValue;
    }
    if (t >= gradient.end) {
        return gradient.endValue;
    }
    const float fraction = static_cast<float>((t - gradient.start) / (gradient.end - gradient.start));
    const double eased = static_cast<double>(pocketMaskImageEasing(fraction));
    return gradient.startValue + (gradient.endValue - gradient.startValue) * eased;
}

uint8_t pocketMaskByte(double value) {
    return static_cast<uint8_t>(std::clamp(static_cast<int32_t>(value * 255.0), 0, 255));
}

void fillGrayAlphaMask(const PocketMaskGradient &blur, size_t length, uint8_t *buffer) {
    const double denominator = length > 1 ? static_cast<double>(length - 1) : 1.0;
    for (size_t pixel = 0; pixel < length; ++pixel) {
        const double t = static_cast<double>(pixel) / denominator;
        const uint8_t byte = pocketMaskByte(pocketMaskRampValue(blur, t));
        buffer[pixel * 2] = byte;
        buffer[pixel * 2 + 1] = byte;
    }
}

void fillBlurAndFillMask(
    const PocketMaskGradient &blur, const PocketMaskGradient &fill, size_t length, uint8_t *buffer
) {
    const double denominator = length > 1 ? static_cast<double>(length - 1) : 1.0;
    for (size_t pixel = 0; pixel < length; ++pixel) {
        const double t = static_cast<double>(pixel) / denominator;
        buffer[pixel * 4] = 0;
        buffer[pixel * 4 + 1] = pocketMaskByte(pocketMaskRampValue(fill, t));
        buffer[pixel * 4 + 2] = pocketMaskByte(pocketMaskRampValue(blur, t));
        buffer[pixel * 4 + 3] = 0xFF;
    }
}

PocketMaskGradient orderedGradient(PocketMaskGradient gradient) {
    if (gradient.start <= gradient.end) {
        return gradient;
    }
    return {gradient.end, gradient.endValue, gradient.start, gradient.startValue};
}

class PocketMaskImageSource final : public ipr::ImageSource {
    public:
    PocketMaskImageSource(PocketMaskImage image, size_t channelOffset)
        : image_(std::move(image)), channelOffset_(channelOffset) {}

    ipr::Size pixelSize() const override {
        return {static_cast<double>(image_.width), static_cast<double>(image_.height)};
    }

    bool rasterize(size_t width, size_t height, ipr::Size, std::vector<uint8_t> &pixels) const override {
        if (image_.width == 0 || image_.height == 0) {
            return false;
        }
        const size_t bytesPerPixel = image_.format == PocketMaskImageFormat::GrayAlpha ? 2 : 4;
        pixels.resize(width * height * 4);
        for (size_t row = 0; row < height; ++row) {
            const size_t sourceRow = std::min(image_.height - 1, row * image_.height / height);
            for (size_t column = 0; column < width; ++column) {
                const size_t sourceColumn = std::min(image_.width - 1, column * image_.width / width);
                const size_t source = (sourceRow * image_.width + sourceColumn) * bytesPerPixel;
                const uint8_t alpha = image_.bytes[source + channelOffset_];
                uint8_t *texel = pixels.data() + (row * width + column) * 4;
                texel[0] = alpha;
                texel[1] = alpha;
                texel[2] = alpha;
                texel[3] = alpha;
            }
        }
        return true;
    }

    private:
    PocketMaskImage image_;
    size_t channelOffset_;
};
} // namespace

float pocketMaskImageEasing(float input) {
    return static_cast<float>(evaluateCubicBezier(0.42, 0.0, 0.58, 1.0, static_cast<double>(input), 1e-5));
}

size_t pocketMaskImageLength(double displayScale) {
    if (!std::isfinite(displayScale) || displayScale < 1.0) {
        displayScale = 1.0;
    }
    return static_cast<size_t>(std::trunc(displayScale)) * 128;
}

PocketMaskGradient topEdgeGradient(double startFraction, double startValue, double endValue) {
    return {startFraction, startValue, 1.0, endValue};
}

PocketMaskGradient
thinFilmBlurGradient(double systemItemLength, double pocketLength, double floatingElementsLength) {
    const double bottom = floatingElementsLength > 0.0 ? thinFilmBlurAmountAtBottomWithFloating
                                                       : thinFilmBlurAmountAtBottomWithGlass;
    const double start = std::max(systemItemLength, pocketLength - thinFilmBlurRampMaxHeight);
    return topEdgeGradient(start / pocketLength, 1.0, bottom);
}

PocketMaskGradient thinFilmFillGradient() {
    return topEdgeGradient(0.0, 1.0, 1.0);
}

PocketMaskGradient statusBarGradient() {
    return topEdgeGradient(0.2, 1.0, 0.0);
}

PocketMaskGradient softGradient(
    double systemItemLength,
    double barLength,
    double floatingElementsLength,
    std::optional<double> lastFloatingElementMinLength
) {
    double base = 0.0;
    double offset = 0.0;
    if (!lastFloatingElementMinLength) {
        base = systemItemLength;
        offset = std::max(floatingElementsLength, barLength) * softPocketGradientStartFractionOfBarHeight;
    } else {
        base = *lastFloatingElementMinLength + systemItemLength;
        offset = softPocketGradientStartOffsetFromLastFloatingElement;
    }
    const double gradientStart = base + offset;
    const double height = gradientStart + softPocketGradientHeight;
    return topEdgeGradient(gradientStart / height, 1.0, 0.0);
}

PocketMaskImage createPocketMaskImage(size_t length, bool vertical, PocketMaskGradient gradient) {
    PocketMaskImage image;
    image.width = vertical ? 1 : length;
    image.height = vertical ? length : 1;
    image.format = PocketMaskImageFormat::GrayAlpha;
    image.bytes.resize(length * 2);
    fillGrayAlphaMask(orderedGradient(gradient), length, image.bytes.data());
    return image;
}

PocketMaskImage createPocketBlurAndFillMaskImage(
    size_t length, bool vertical, PocketMaskGradient blur, PocketMaskGradient fill
) {
    PocketMaskImage image;
    image.width = vertical ? 1 : length;
    image.height = vertical ? length : 1;
    image.format = PocketMaskImageFormat::BlurAndFill;
    image.bytes.resize(length * 4);
    fillBlurAndFillMask(orderedGradient(blur), orderedGradient(fill), length, image.bytes.data());
    return image;
}

std::shared_ptr<ipr::ImageContent>
pocketMaskContent(const PocketMaskImage &image, PocketMaskChannel channel) {
    size_t channelOffset = 1;
    if (image.format == PocketMaskImageFormat::BlurAndFill) {
        channelOffset = channel == PocketMaskChannel::Blur ? 2 : 1;
    }
    return std::make_shared<ipr::ImageContent>(std::make_shared<PocketMaskImageSource>(image, channelOffset));
}
} // namespace uiui::detail
