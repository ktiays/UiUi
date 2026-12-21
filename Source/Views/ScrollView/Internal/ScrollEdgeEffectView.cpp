//
//  Created by ktiays on 2026/9/26.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/ScrollView/Internal/ScrollEdgeEffectView.h"
#include "Source/Views/ScrollView/Internal/ScrollPocketMaskImage.h"
#include "UiUi/Animation/ViewAnimation/ViewAnimation.h"
#include "Scene/ImageContent.h"
#include <algorithm>
#include <cmath>

namespace uiui::detail {
namespace {
// Distance the edge effect extends beyond the edge inset.
constexpr double effectOverhang = 40;
// Variable blur fill radius and variant transition duration.
constexpr double fillRadius = 16;
constexpr double switchDuration = 0.2;

class AxialGradientImageSource final : public ipr::ImageSource {
    public:
    AxialGradientImageSource(ipr::Color color, double start, double startAlpha, double endAlpha, size_t rows)
        : color_(color), start_(start), startAlpha_(startAlpha), endAlpha_(endAlpha),
          rows_(std::max<size_t>(1, rows)) {}

    ipr::Size pixelSize() const override {
        return {1, static_cast<double>(rows_)};
    }

    bool rasterize(size_t width, size_t height, ipr::Size, std::vector<uint8_t> &pixels) const override {
        const auto channel = [](double value) {
            return static_cast<uint8_t>(std::lround(std::clamp(value, 0.0, 1.0) * 255.0));
        };
        pixels.resize(width * height * 4);
        for (size_t row = 0; row < height; ++row) {
            const double y = (static_cast<double>(row) + 0.5) / static_cast<double>(height);
            const double fraction = start_ < 1 ? std::clamp((y - start_) / (1 - start_), 0.0, 1.0) : 0.0;
            const double eased = static_cast<double>(pocketMaskImageEasing(static_cast<float>(fraction)));
            const double alpha = color_.alpha * (startAlpha_ + (endAlpha_ - startAlpha_) * eased);
            const uint8_t texel[4] = {
                channel(color_.blue * alpha),
                channel(color_.green * alpha),
                channel(color_.red * alpha),
                channel(alpha)
            };
            for (size_t column = 0; column < width; ++column) {
                std::copy(texel, texel + 4, pixels.data() + (row * width + column) * 4);
            }
        }
        return true;
    }

    private:
    ipr::Color color_;
    double start_;
    double startAlpha_;
    double endAlpha_;
    size_t rows_;
};

std::shared_ptr<ipr::ImageContent>
gradientContent(ipr::Color color, double start, double startAlpha, double endAlpha, size_t rows) {
    return std::make_shared<ipr::ImageContent>(
        std::make_shared<AxialGradientImageSource>(color, start, startAlpha, endAlpha, rows)
    );
}

std::shared_ptr<ipr::ImageContent> colorContent(ipr::Color color) {
    return gradientContent(color, 0, 1, 1, 1);
}

void setLayerFrame(ipr::Layer &layer, ipr::Rect frame) {
    layer.setBounds({0, 0, frame.size.width, frame.size.height});
    layer.setPosition({frame.origin.x + frame.size.width / 2, frame.origin.y + frame.size.height / 2});
}

double pocketHeight(const ScrollEdgeEffectConfiguration &configuration) {
    switch (configuration.variant) {
        case ScrollEdgeEffectVariant::StatusBar:
            return configuration.statusBarInset;
        case ScrollEdgeEffectVariant::ThinFilm:
            return configuration.effectInset;
        case ScrollEdgeEffectVariant::Soft:
            return configuration.effectInset + effectOverhang;
    }
    return 0;
}

double replayOpacity(const ScrollEdgeEffectConfiguration &configuration) {
    if (!configuration.tint) {
        return 0;
    }
    switch (configuration.variant) {
        case ScrollEdgeEffectVariant::StatusBar:
            return 0;
        case ScrollEdgeEffectVariant::ThinFilm:
            return configuration.dark ? 0.6 : 0.5;
        case ScrollEdgeEffectVariant::Soft:
            return 0.5;
    }
    return 0;
}
} // namespace

void ScrollEdgeEffectView::Transition::set(double target, bool animated) {
    // A change that keeps the target leaves a running transition alone.
    if (running && target == to) {
        return;
    }
    if (!animated || value == target) {
        from = to = value = target;
        running = false;
        return;
    }
    from = value;
    to = target;
    elapsed = 0;
    running = true;
}

bool ScrollEdgeEffectView::Transition::advance(double delta) {
    if (!running) {
        return false;
    }
    elapsed += delta;
    const double fraction = std::min(1.0, elapsed / switchDuration);
    value = from + (to - from) * ViewAnimation::progress(AnimationCurve::EaseInOut, fraction);
    running = fraction < 1;
    return running;
}

ScrollEdgeEffectView::ScrollEdgeEffectView() {
    setUserInteractionEnabled(false);
    layer()->setName("ScrollEdgeEffect");
    container_ = std::make_shared<ipr::Layer>();
    container_->setClipToBounds(true);
    replay_ = std::make_shared<ipr::Layer>();
    replay_->setName("Replay");
    pocket_ = std::make_shared<ipr::BackdropLayer>();
    pocket_->setName("Pocket");
    // UIKit's pocket captures at half resolution (CABackdropLayer scale 0.5, every variant).
    pocket_->setScale(0.5);
    blurMask_ = std::make_shared<ipr::Layer>();
    blurMask_->setCompositesInParent(false);
    pocket_->addSublayer(blurMask_);
    keyline_ = std::make_shared<ipr::Layer>();
    keyline_->setName("Keyline");
    container_->addSublayer(replay_);
    container_->addSublayer(pocket_);
    container_->addSublayer(keyline_);
    layer()->addSublayer(container_);
    blur_->setNormalizesEdges(true);
    blur_->setFillRadius(fillRadius);
    ipr::ColorMatrix matrix = ipr::ColorMatrix::saturation(1.25f);
    matrix.m15 = 0.03f;
    matrix.m25 = 0.03f;
    matrix.m35 = 0.03f;
    saturation_->setColorMatrix(matrix);
}

void ScrollEdgeEffectView::configure(
    const ScrollEdgeEffectConfiguration &configuration, bool variantAnimated
) {
    if (configured_ && configuration == configuration_) {
        return;
    }
    if (!configured_) {
        // Hidden until content lies under the edge.
        View::performWithoutAnimation([&] { setAlpha(0); });
    }
    const bool switches = configured_ && configuration.variant != configuration_.variant;
    configuration_ = configuration;
    configured_ = true;
    const bool wasRunning = pocketHeight_.running || replayOpacity_.running;
    pocketHeight_.set(pocketHeight(configuration), variantAnimated && switches);
    replayOpacity_.set(replayOpacity(configuration), variantAnimated && switches);
    switch (configuration.variant) {
        case ScrollEdgeEffectVariant::ThinFilm:
            replayHeight_ = pocketHeight(configuration);
            break;
        case ScrollEdgeEffectVariant::Soft:
            replayHeight_ = configuration.effectInset + effectOverhang;
            break;
        case ScrollEdgeEffectVariant::StatusBar:
            if (!replayOpacity_.running) {
                replayHeight_ = 0;
            }
            break;
    }
    if (!wasRunning && (pocketHeight_.running || replayOpacity_.running)) {
        transitionTimestamp_ = -1;
        setNeedsAnimationUpdate();
    }
    applyFilters();
    applyGeometry();
}

void ScrollEdgeEffectView::applyFilters() {
    // Configure the pocket's filters, masks, and tint image. The masks are 1 x (128 x scale) pocket mask
    // images stretched over the pocket; the variable blur reads a mask's alpha, so each mask layer
    // carries the image's blur or fill channel as its alpha.
    const auto &c = configuration_;
    const double height = pocketHeight(c);
    const size_t maskLength = pocketMaskImageLength(c.displayScale);
    blur_->setFillLightenOpacity(c.dark ? 0.4 : 0.6);
    blur_->setFillDarkenOpacity(c.dark ? 0.6 : 0.4);
    blur_->setFillNormalOpacity(c.dark ? 0 : 0.25);
    blur_->setFade(c.variant == ScrollEdgeEffectVariant::Soft);
    keyline_->setContent(nullptr);
    replay_->setContent(nullptr);
    // The configuration has no floating elements (floatingElementsLength 0,
    // lastFloatingElementMinLength nil).
    switch (c.variant) {
        case ScrollEdgeEffectVariant::ThinFilm: {
            // The blur eases from full strength below the status bar (at most 64 points above the
            // bottom) to a quarter at the bottom; without a bar (the hard style) the mask is uniform
            // (1.0 throughout) so the variable blur remains active across the full region. The fill's
            // channel is uniform everywhere.
            blur_->setRadius(2 + std::clamp((c.barHeight - 54) / 44, 0.0, 1.0) * 0.5);
            const auto image = createPocketBlurAndFillMaskImage(
                maskLength,
                true,
                c.ramps ? thinFilmBlurGradient(c.statusBarInset, height, 0) : topEdgeGradient(0.0, 1.0, 1.0),
                thinFilmFillGradient()
            );
            blurMask_->setContent(pocketMaskContent(image, PocketMaskChannel::Blur));
            blur_->setMask(blurMask_);
            blur_->setFillMask(nullptr);
            pocket_->setFilters({blur_, saturation_});
            if (c.tint) {
                replay_->setContent(colorContent(*c.tint));
            }
            const ipr::Color line = c.dark ? ipr::Color{1, 1, 1, 0.1} : ipr::Color{0, 0, 0, 0.1};
            keyline_->setContent(colorContent(line));
            break;
        }
        case ScrollEdgeEffectVariant::StatusBar: {
            // Gray and alpha ease from one to zero below a fifth of the pocket; the fill follows. The
            // tint keeps its color while it fades out of a thin film.
            if (c.tint) {
                replay_->setContent(colorContent(*c.tint));
            }
            blur_->setRadius(2);
            blurMask_->setContent(pocketMaskContent(
                createPocketMaskImage(maskLength, true, statusBarGradient()), PocketMaskChannel::Blur
            ));
            blur_->setMask(blurMask_);
            blur_->setFillMask(blurMask_);
            pocket_->setFilters({blur_});
            break;
        }
        case ScrollEdgeEffectVariant::Soft: {
            // The blur, its fill and the tint fade out below the status bar. The blur and the fill
            // come from the same descriptor, so the image's two channels are equal and one mask layer
            // serves both.
            const auto gradient = softGradient(c.statusBarInset, c.barHeight, 0, std::nullopt);
            blur_->setRadius(1.5);
            const auto image = createPocketBlurAndFillMaskImage(maskLength, true, gradient, gradient);
            blurMask_->setContent(pocketMaskContent(image, PocketMaskChannel::Blur));
            blur_->setMask(blurMask_);
            blur_->setFillMask(blurMask_);
            pocket_->setFilters({blur_});
            if (c.tint) {
                const double rows = std::ceil(replayHeight_ * std::max(1.0, c.displayScale));
                replay_->setContent(gradientContent(
                    *c.tint,
                    gradient.start,
                    gradient.startValue,
                    gradient.endValue,
                    static_cast<size_t>(std::max(1.0, rows))
                ));
            }
            break;
        }
    }
}

void ScrollEdgeEffectView::applyGeometry() {
    const auto &c = configuration_;
    const double width = c.width;
    const double viewHeight = c.effectInset + effectOverhang;
    const double height = std::max(0.0, pocketHeight_.value);
    setLayerFrame(*container_, {0, 0, width, viewHeight});
    setLayerFrame(*pocket_, {0, 0, width, height});
    setLayerFrame(*blurMask_, {0, 0, width, height});
    setLayerFrame(*replay_, {0, 0, width, replayHeight_});
    replay_->setOpacity(replayOpacity_.value);
    // One device pixel at the pocket's bottom.
    const double hairline = 1 / std::max(1.0, c.displayScale);
    setLayerFrame(*keyline_, {0, height - hairline, width, hairline});
    keyline_->setOpacity(c.variant == ScrollEdgeEffectVariant::ThinFilm ? 1 : 0);
}

void ScrollEdgeEffectView::setShown(bool shown, bool animated) {
    // As a view's alpha: writing the value it already has changes nothing, even without animation, so
    // a running fade continues; a new value without animation replaces it at once.
    const double target = shown ? 1 : 0;
    if (target == visibilityTarget_) {
        return;
    }
    visibilityTarget_ = target;
    if (!animated) {
        visibility_ = target;
        visibilityVelocity_ = 0;
        visibilityTimestamp_ = -1;
        View::performWithoutAnimation([&] { setAlpha(target); });
        return;
    }
    // A fresh spring from the presented alpha (UIView animateWithSpringDuration:0.35 bounce:0
    // options:BeginFromCurrentState).
    visibilityVelocity_ = 0;
    visibilityTimestamp_ = -1;
    setNeedsAnimationUpdate();
}

bool ScrollEdgeEffectView::advanceAnimations(double timestamp) {
    bool pending = false;
    if (visibility_ != visibilityTarget_ || visibilityVelocity_ != 0) {
        static const Spring spring = Spring::fromResponse(0.35, 1.0);
        const double delta = visibilityTimestamp_ < 0 ? 0 : std::max(0.0, timestamp - visibilityTimestamp_);
        visibilityTimestamp_ = timestamp;
        spring.update(visibility_, visibilityVelocity_, visibilityTarget_, delta);
        if (std::abs(visibility_ - visibilityTarget_) < 0.001 && std::abs(visibilityVelocity_) < 0.01) {
            visibility_ = visibilityTarget_;
            visibilityVelocity_ = 0;
            visibilityTimestamp_ = -1;
        } else {
            pending = true;
        }
        View::performWithoutAnimation([&] { setAlpha(std::clamp(visibility_, 0.0, 1.0)); });
    }
    if (pocketHeight_.running || replayOpacity_.running) {
        const double delta = transitionTimestamp_ < 0 ? 0 : std::max(0.0, timestamp - transitionTimestamp_);
        transitionTimestamp_ = timestamp;
        const bool height = pocketHeight_.advance(delta);
        const bool opacity = replayOpacity_.advance(delta);
        if (!opacity && configuration_.variant == ScrollEdgeEffectVariant::StatusBar) {
            replayHeight_ = 0;
        }
        applyGeometry();
        pending |= height || opacity;
        if (!height && !opacity) {
            transitionTimestamp_ = -1;
        }
    }
    return pending;
}
} // namespace uiui::detail
