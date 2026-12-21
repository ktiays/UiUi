//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/PageControl/PageControl.h"
#include "UiUi/Animation/Spring.h"
#include "UiUi/Animation/VelocityIntegrator/VelocityIntegrator.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Events/Timer/Timer.h"
#include "UiUi/Events/Touch.h"
#include "UiUi/Feedback/ImpactFeedbackGenerator/ImpactFeedbackGenerator.h"
#include "UiUi/Feedback/SelectionFeedbackGenerator/SelectionFeedbackGenerator.h"
#include "UiUi/Gestures/LongPressGestureRecognizer/LongPressGestureRecognizer.h"
#include "UiUi/Gestures/PanGestureRecognizer/PanGestureRecognizer.h"
#include "UiUi/Gestures/TapGestureRecognizer/TapGestureRecognizer.h"
#include "UiUi/Images/ImageConfiguration.h"
#include "UiUi/Text/Font/Font.h"
#include "UiUi/Views/ImageView/ImageView.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace uiui {
namespace {

constexpr int defaultMaxVisibleIndicators = 10;
constexpr int minimumFittingIndicatorFloor = 5;
constexpr double phoneAndPadIndicatorSpacing = 8.0;
constexpr double macIndicatorSpacing = 12.0;
constexpr double platterAlongInset = 14.0;
constexpr double platterCrossInset = 8.0;
constexpr double fallbackPhoneDotLength = 7.5;
constexpr double fallbackMacDotLength = 8.0;
constexpr double maximumCustomRasterExtent = 42.0;
constexpr double scrubLongPressMinimumDuration = 0.15;
constexpr double scrubInitialDeadband = 16.0;
constexpr double scrubHyperExtenderMaxDistance = 20.0;
constexpr double scrubRubberbandStretchAlong = 1.0 / 16.0;
constexpr double scrubRubberbandShrinkCross = 1.0 / 9.0;
constexpr double scrubContentActiveScale = 1.05;
constexpr double flickToEndVelocityThreshold = 800.0;
constexpr double successiveTapResetDelay = 0.75;
constexpr double pageSpringResponse = 0.15;
constexpr double scrubSpringResponse = 0.25;
constexpr double platterSpringResponse = 0.10;
constexpr double activeFadeInDuration = 1.0 / 64.0;
constexpr double discreteFadeOutDuration = 0.125;
constexpr double programmaticFadeOutDuration = 0.25;
constexpr double springPositionEpsilon = 1e-4;
constexpr double springVelocityEpsilon = 1e-3;

enum class ResolvedLayoutDirection : int {
    HorizontalForward = 0,
    HorizontalReversed = 1,
    VerticalForward = 2,
    VerticalReversed = 3
};

bool isVerticalDirection(ResolvedLayoutDirection resolved) {
    return resolved == ResolvedLayoutDirection::VerticalForward ||
           resolved == ResolvedLayoutDirection::VerticalReversed;
}

bool isReversedDirection(ResolvedLayoutDirection resolved) {
    return resolved == ResolvedLayoutDirection::HorizontalReversed ||
           resolved == ResolvedLayoutDirection::VerticalReversed;
}

double effectiveDisplayScale(const TraitCollection &traits) {
    if (std::isfinite(traits.displayScale) && traits.displayScale > 0.0) {
        return traits.displayScale;
    }
    return 3.0;
}

double ceilToScale(double value, double scale) {
    return std::ceil(value * scale - 1e-9) / scale;
}

double evaluateCubicTimingCurve(double x1, double y1, double x2, double y2, double x, double epsilon) {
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

double solveIndicatorTransformCurve(double u) {
    const double clamped = std::clamp(u, 0.0, 1.0);
    if (clamped <= 0.0) {
        return 0.0;
    }
    if (clamped >= 1.0) {
        return 1.0;
    }
    return std::abs(evaluateCubicTimingCurve(0.375, -0.125, -0.3125, 0.125, clamped, 1e-5));
}

// Phone/Pad use Footnote + Small capped to ExtraExtraLarge; Mac uses point size 8.0.
ImageSymbolConfiguration symbolConfigurationForTraits(const TraitCollection &traits) {
    const double scale = effectiveDisplayScale(traits);
    if (traits.userInterfaceIdiom == UserInterfaceIdiom::Mac) {
        auto config = ImageSymbolConfiguration::withPointSize(8.0);
        config.displayScale = scale;
        return config;
    }
    TraitCollection capped = traits;
    if (capped.preferredContentSizeCategory > ContentSizeCategory::ExtraExtraLarge) {
        capped.preferredContentSizeCategory = ContentSizeCategory::ExtraExtraLarge;
    }
    const double pointSize = Font::preferredFont(FontTextStyle::Footnote, capped).pointSize();
    auto config = ImageSymbolConfiguration::withPointSize(
        pointSize, ImageSymbolWeight::Regular, ImageSymbolScale::Small
    );
    config.displayScale = scale;
    return config;
}

std::shared_ptr<const Image> configureIndicatorImage(
    const std::shared_ptr<const Image> &image, const ImageSymbolConfiguration &preferredConfig
) {
    if (!image) {
        return nullptr;
    }
    if (!image->isSymbolImage()) {
        return image;
    }
    if (const auto *existing = image->symbolConfiguration()) {
        return image->withConfiguration(preferredConfig.applying(*existing));
    }
    return image->withConfiguration(preferredConfig);
}

ipr::Size measuredSizeForConfiguredImage(
    const std::shared_ptr<const Image> &configuredImage, const TraitCollection &traits
) {
    if (!configuredImage) {
        const double fallback = traits.userInterfaceIdiom == UserInterfaceIdiom::Mac ? fallbackMacDotLength
                                                                                     : fallbackPhoneDotLength;
        return {fallback, fallback};
    }
    ipr::Size size = configuredImage->size();
    if (!configuredImage->isSymbolImage()) {
        const double maxExtent = std::max(size.width, size.height);
        if (maxExtent > maximumCustomRasterExtent && maxExtent > 0.0) {
            const double factor = maximumCustomRasterExtent / maxExtent;
            size.width *= factor;
            size.height *= factor;
        }
    }
    return size;
}

Color interpolateColor(const Color &from, const Color &to, double progress, const TraitCollection &traits) {
    const float t = static_cast<float>(std::clamp(progress, 0.0, 1.0));
    const ipr::Color a = from.components(traits);
    const ipr::Color b = to.components(traits);
    return Color(
        a.red + (b.red - a.red) * t,
        a.green + (b.green - a.green) * t,
        a.blue + (b.blue - a.blue) * t,
        a.alpha + (b.alpha - a.alpha) * t
    );
}

struct SpringValue {
    double value = 0.0;
    double velocity = 0.0;
    double target = 0.0;
    bool animating = false;

    void setImmediate(double next) {
        value = next;
        target = next;
        velocity = 0.0;
        animating = false;
    }

    void setTarget(double next) {
        target = next;
        if (std::abs(value - target) <= springPositionEpsilon &&
            std::abs(velocity) <= springVelocityEpsilon) {
            setImmediate(next);
            return;
        }
        animating = true;
    }

    bool advance(const Spring &spring, double dt) {
        if (!animating) {
            return false;
        }
        if (dt > 0.0) {
            spring.update(value, velocity, target, dt);
        }
        if (std::abs(value - target) <= springPositionEpsilon &&
            std::abs(velocity) <= springVelocityEpsilon) {
            value = target;
            velocity = 0.0;
            animating = false;
            return false;
        }
        return true;
    }
};

struct LinearRamp {
    double value = 0.0;
    double startValue = 0.0;
    double target = 0.0;
    double elapsed = 0.0;
    double duration = 0.0;
    bool animating = false;

    void setImmediate(double next) {
        value = next;
        startValue = next;
        target = next;
        elapsed = 0.0;
        duration = 0.0;
        animating = false;
    }

    void animateTo(double next, double rampDuration) {
        if (rampDuration <= 0.0 || std::abs(value - next) <= 1e-5) {
            setImmediate(next);
            return;
        }
        startValue = value;
        target = next;
        elapsed = 0.0;
        duration = rampDuration;
        animating = true;
    }

    bool advance(double dt) {
        if (!animating) {
            return false;
        }
        elapsed += std::max(0.0, dt);
        if (elapsed >= duration) {
            setImmediate(target);
            return false;
        }
        const double fraction = std::clamp(elapsed / duration, 0.0, 1.0);
        value = startValue + (target - startValue) * fraction;
        return true;
    }
};

class PageIndicatorView final : public View {
    public:
    PageIndicatorView() {
        setUserInteractionEnabled(false);
        layer()->setName("PageIndicatorView");

        fallbackDotLayer_ = std::make_shared<ipr::Layer>();
        fallbackDotLayer_->setName("PageIndicatorFallbackDot");
        fallbackDotLayer_->setCornerCurve(ipr::CornerCurve::Circular);
        fallbackDotLayer_->setCompositesInParent(false);
        layer()->addSublayer(fallbackDotLayer_);
    }

    static std::shared_ptr<PageIndicatorView> create() {
        auto indicator = std::make_shared<PageIndicatorView>();
        indicator->passiveImageView_ = std::make_shared<ImageView>();
        indicator->passiveImageView_->setUserInteractionEnabled(false);
        indicator->addSubview(indicator->passiveImageView_);

        indicator->activeImageView_ = std::make_shared<ImageView>();
        indicator->activeImageView_->setUserInteractionEnabled(false);
        indicator->activeImageView_->setHidden(true);
        indicator->addSubview(indicator->activeImageView_);
        return indicator;
    }

    void configure(
        const std::shared_ptr<const Image> &passiveImage,
        ipr::Size passiveSize,
        const std::shared_ptr<const Image> &activeImage,
        ipr::Size activeSize,
        const Color &inactiveColor,
        const Color &activeColor,
        double activeProgress,
        const TraitCollection &traits
    ) {
        const double blend = std::clamp(activeProgress, 0.0, 1.0);
        const auto area = bounds().size;

        if (!passiveImage && !activeImage) {
            passiveImageView_->setHidden(true);
            activeImageView_->setHidden(true);
            fallbackDotLayer_->setCompositesInParent(true);
            const ipr::Size dotSize = passiveSize;
            fallbackDotLayer_->setBounds({0.0, 0.0, dotSize.width, dotSize.height});
            fallbackDotLayer_->setPosition({area.width * 0.5, area.height * 0.5});
            fallbackDotLayer_->setCornerRadius(std::min(dotSize.width, dotSize.height) * 0.5);
            const Color blended = interpolateColor(inactiveColor, activeColor, blend, traits);
            fallbackDotLayer_->setBackgroundColor(blended.components(traits));
            return;
        }

        fallbackDotLayer_->setCompositesInParent(false);
        const bool sameImage = (passiveImage == activeImage);
        if (sameImage) {
            activeImageView_->setHidden(true);
            passiveImageView_->setHidden(false);
            applyImageToView(*passiveImageView_, passiveImage, passiveSize, area);
            passiveImageView_->setAlpha(1.0);
            passiveImageView_->setTintColor(interpolateColor(inactiveColor, activeColor, blend, traits));
            return;
        }

        passiveImageView_->setHidden(blend >= 1.0 - 1e-5 || !passiveImage);
        activeImageView_->setHidden(blend <= 1e-5 || !activeImage);
        if (passiveImage) {
            applyImageToView(*passiveImageView_, passiveImage, passiveSize, area);
            passiveImageView_->setTintColor(inactiveColor.resolvedColor(traits));
            passiveImageView_->setAlpha(1.0 - blend);
        }
        if (activeImage) {
            applyImageToView(*activeImageView_, activeImage, activeSize, area);
            activeImageView_->setTintColor(activeColor.resolvedColor(traits));
            activeImageView_->setAlpha(blend);
        }
    }

    private:
    static void applyImageToView(
        ImageView &view, const std::shared_ptr<const Image> &image, ipr::Size measuredSize, ipr::Size slotSize
    ) {
        const bool downscaledRaster = image && !image->isSymbolImage() &&
                                      (measuredSize.width < image->size().width - 1e-5 ||
                                       measuredSize.height < image->size().height - 1e-5);
        view.setContentGravity(
            downscaledRaster ? ipr::ContentGravity::ResizeAspect : ipr::ContentGravity::Center
        );
        view.setImage(image);
        view.setFrame(
            {(slotSize.width - measuredSize.width) * 0.5,
             (slotSize.height - measuredSize.height) * 0.5,
             measuredSize.width,
             measuredSize.height}
        );
    }

    std::shared_ptr<ImageView> passiveImageView_;
    std::shared_ptr<ImageView> activeImageView_;
    std::shared_ptr<ipr::Layer> fallbackDotLayer_;
};

struct PageImageMetrics {
    std::shared_ptr<const Image> passiveImage;
    ipr::Size passiveSize;
    std::shared_ptr<const Image> activeImage;
    ipr::Size activeSize;
    ipr::Size slotSize;
};

} // namespace

struct PageControl::Storage {
    int numberOfPages_ = 0;
    int currentPage_ = 0;
    int displayedPage_ = -1;
    bool hidesForSinglePage_ = false;
    PageControlBackgroundStyle backgroundStyle_ = PageControlBackgroundStyle::Automatic;
    PageControlDirection direction_ = PageControlDirection::Natural;
    PageControlInteractionState interactionState_ = PageControlInteractionState::None;
    bool allowsContinuousInteraction_ = true;
    bool isScrubbing_ = false;
    bool isPlatterExpanded_ = false;
    bool hasGlassBackground_ = false;
    bool prepared_ = false;
    bool hasCompletedInitialLayout_ = false;

    std::optional<Color> pageIndicatorTintColor_;
    std::optional<Color> currentPageIndicatorTintColor_;

    std::shared_ptr<const Image> preferredIndicatorImage_;
    std::shared_ptr<const Image> preferredCurrentPageIndicatorImage_;
    std::unordered_map<int, std::shared_ptr<const Image>> customIndicatorImages_;
    std::unordered_map<int, std::shared_ptr<const Image>> customCurrentPageIndicatorImages_;
    std::shared_ptr<const VisualEffect> platterEffect_;

    std::shared_ptr<View> contentView_;
    std::shared_ptr<VisualEffectView> backgroundView_;
    std::shared_ptr<View> indicatorContentView_;

    // Active indicator views keyed by page index and reusable indicator pool.
    std::unordered_map<int, std::shared_ptr<PageIndicatorView>> activeIndicators_;
    std::vector<std::shared_ptr<PageIndicatorView>> reusableIndicators_;
    std::unordered_map<int, LinearRamp> indicatorExpandProgress_;

    // Gestures and haptic generators.
    std::shared_ptr<TapGestureRecognizer> tapRecognizer_;
    std::shared_ptr<LongPressGestureRecognizer> scrubRecognizer_;
    std::shared_ptr<SelectionFeedbackGenerator> selectionFeedback_;
    std::shared_ptr<ImpactFeedbackGenerator> joggingFeedback_;

    // In-process spring states.
    SpringValue displayedPagePosition_;
    SpringValue scrubProgress_;
    SpringValue contentScale_{1.0, 0.0, 1.0, false};
    SpringValue platterAlpha_;
    std::optional<double> lastAnimationTimestamp_;

    // Sliding window state (_continuousStartIndex, _numberOfVisibleIndicators).
    double continuousStartIndex_ = 0.0;
    int visibleIndicatorCount_ = 0;

    // Discrete successive-tap lock state.
    PointerKind lastTouchKind_ = PointerKind::Touch;
    int previousMoveDirection_ = 0;
    double previousTouchLocation_ = 0.0;
    double lastTapTimestamp_ = -std::numeric_limits<double>::infinity();
    std::shared_ptr<Timer> successiveTapResetTimer_;

    bool didScrubPastInitialThreshold_ = false;
    double scrubStartControlCoord_ = 0.0;
    double scrubStartIndicatorContentCoord_ = 0.0;
    double panDistance_ = 0.0;
    double joggingDistance_ = 0.0;
    int jogTickCounter_ = 0;
    ipr::Point lastScrubSampleInControl_{};
    ipr::Point lastScrubVelocity_{};
    VelocityIntegrator velocityIntegrator_{
        VelocityIntegrator::Configuration{20, 0.12, 1.0, 1.0, 1.0, false, true}
    };

    ResolvedLayoutDirection resolvedDirection(const PageControl &control) const {
        switch (direction_) {
            case PageControlDirection::Natural:
                return control.shouldReverseLayoutDirection() ? ResolvedLayoutDirection::HorizontalReversed
                                                              : ResolvedLayoutDirection::HorizontalForward;
            case PageControlDirection::LeftToRight:
                return ResolvedLayoutDirection::HorizontalForward;
            case PageControlDirection::RightToLeft:
                return ResolvedLayoutDirection::HorizontalReversed;
            case PageControlDirection::TopToBottom:
                return ResolvedLayoutDirection::VerticalForward;
            case PageControlDirection::BottomToTop:
                return ResolvedLayoutDirection::VerticalReversed;
        }
        return ResolvedLayoutDirection::HorizontalForward;
    }

    double indicatorSpacing(const TraitCollection &traits) const {
        return traits.userInterfaceIdiom == UserInterfaceIdiom::Mac ? macIndicatorSpacing
                                                                    : phoneAndPadIndicatorSpacing;
    }

    int maxVisibleIndicators() const {
        return defaultMaxVisibleIndicators;
    }

    std::shared_ptr<VisualEffect> resolvedVisualEffect() const {
        if (platterEffect_) {
            return platterEffect_->clone();
        }
        return BlurEffect::effectWithStyle(BlurEffectStyle::SystemThinMaterial);
    }

    Color indicatorColorForEnabled(bool active, const TraitCollection &traits) const {
        if (active) {
            if (currentPageIndicatorTintColor_.has_value()) {
                return *currentPageIndicatorTintColor_;
            }
            return Color::white();
        }
        const bool highContrast = (traits.accessibilityContrast == AccessibilityContrast::High);
        if (!isPlatterExpanded_) {
            if (pageIndicatorTintColor_.has_value()) {
                return *pageIndicatorTintColor_;
            }
            return Color::withWhite(1.0F, highContrast ? 0.55F : 0.45F);
        }
        if (backgroundStyle_ == PageControlBackgroundStyle::Prominent &&
            pageIndicatorTintColor_.has_value()) {
            return *pageIndicatorTintColor_;
        }
        const bool isDark = (traits.userInterfaceStyle == UserInterfaceStyle::Dark);
        return Color::withWhite(isDark ? 1.0F : 0.0F, highContrast ? 0.45F : 0.25F);
    }

    std::shared_ptr<const Image> defaultIndicatorSymbol(const ImageSymbolConfiguration &symbolConfig) const {
        return Image::systemNamed("circlebadge.fill", symbolConfig);
    }

    PageImageMetrics metricsForPage(
        int page,
        const TraitCollection &traits,
        const ImageSymbolConfiguration &symbolConfig,
        const std::shared_ptr<const Image> &defaultSymbol
    ) const {
        std::shared_ptr<const Image> rawPassive;
        if (page >= 0 && page < numberOfPages_) {
            if (const auto it = customIndicatorImages_.find(page); it != customIndicatorImages_.end()) {
                rawPassive = it->second;
            }
        }
        if (!rawPassive) {
            rawPassive = preferredIndicatorImage_;
        }
        const auto passive = rawPassive ? configureIndicatorImage(rawPassive, symbolConfig) : defaultSymbol;
        const ipr::Size passiveSize = measuredSizeForConfiguredImage(passive, traits);

        std::shared_ptr<const Image> rawActive;
        if (page >= 0 && page < numberOfPages_) {
            if (const auto it = customCurrentPageIndicatorImages_.find(page);
                it != customCurrentPageIndicatorImages_.end()) {
                rawActive = it->second;
            }
        }
        if (!rawActive) {
            rawActive = preferredCurrentPageIndicatorImage_;
        }
        if (!rawActive) {
            rawActive = rawPassive;
        }
        const auto active = rawActive ? configureIndicatorImage(rawActive, symbolConfig) : defaultSymbol;
        const ipr::Size activeSize = measuredSizeForConfiguredImage(active, traits);

        const ipr::Size slotSize{
            std::max(passiveSize.width, activeSize.width), std::max(passiveSize.height, activeSize.height)
        };
        return {passive, passiveSize, active, activeSize, slotSize};
    }

    double slotAlongLength(const PageImageMetrics &metrics, bool vertical) const {
        return vertical ? metrics.slotSize.height : metrics.slotSize.width;
    }

    double slotCrossLength(const PageImageMetrics &metrics, bool vertical) const {
        return vertical ? metrics.slotSize.width : metrics.slotSize.height;
    }

    int visibleCountFittingContentLength(
        double availableContentLength,
        int maxCap,
        const std::vector<PageImageMetrics> &pageMetrics,
        double spacing,
        bool vertical
    ) const {
        if (numberOfPages_ <= 0) {
            return 0;
        }
        const int upper = std::min(numberOfPages_, maxCap);
        if (!std::isfinite(availableContentLength) || availableContentLength <= 0.0) {
            return upper;
        }
        const int startIndex = std::clamp(
            static_cast<int>(std::floor(continuousStartIndex_)), 0, std::max(0, numberOfPages_ - 1)
        );
        double accumulated = 0.0;
        int count = 0;
        for (int idx = 0; idx < upper; ++idx) {
            const int page = std::min(startIndex + idx, numberOfPages_ - 1);
            const double itemLength =
                slotAlongLength(pageMetrics[static_cast<size_t>(page)], vertical) + (idx > 0 ? spacing : 0.0);
            if (idx > 0 && accumulated + itemLength > availableContentLength + 1e-6) {
                break;
            }
            accumulated += itemLength;
            ++count;
        }
        return std::max(1, count);
    }

    double indicatorScaleForPage(int page) const {
        if (page < 0 || page >= numberOfPages_) {
            return 0.0;
        }
        const int visibleCount = visibleIndicatorCount_ > 0
                                     ? visibleIndicatorCount_
                                     : std::min(numberOfPages_, maxVisibleIndicators());
        if (numberOfPages_ <= visibleCount || visibleCount <= 0) {
            return 1.0;
        }

        const double s = continuousStartIndex_;
        const double v = static_cast<double>(visibleCount);
        const double n = static_cast<double>(numberOfPages_);
        const int margin = std::clamp((visibleCount - 2) / 2, 0, 2);
        const double m = static_cast<double>(margin);
        const double rel = static_cast<double>(page) - s;

        if (margin == 0) {
            if (rel <= -1.0 || rel >= v) {
                return 0.0;
            }
            double u = 1.0;
            if (rel < 0.0 && s > 0.0) {
                u = rel + 1.0;
            } else if (rel > v - 1.0 && s < n - v) {
                u = v - rel;
            }
            return solveIndicatorTransformCurve(u);
        }

        double u = 1.0;
        // Leading boundary and overflow ramp.
        if (rel < m) {
            if (s <= 0.001) {
                u = 1.0;
            } else if (s < 0.999 && margin == 2) {
                if (page == 0) {
                    u = rel + 1.0;
                } else if (page == 1) {
                    u = (rel + 0.5) / 1.5;
                } else {
                    u = (rel + 1.0) / (m + 1.0);
                }
            } else if (s < 0.999 && margin == 1 && page == 0) {
                u = rel + 1.0;
            } else {
                u = (rel + 1.0) / (m + 1.0);
            }
        }

        // Trailing boundary and overflow ramp.
        const double tail = (n - v) - s;
        if (rel > v - 1.0 - m) {
            double trailingU = 1.0;
            if (tail <= 0.001) {
                trailingU = 1.0;
            } else if (tail < 0.999 && margin == 2) {
                if (page == numberOfPages_ - 1) {
                    trailingU = v - rel;
                } else if (page == numberOfPages_ - 2) {
                    trailingU = (v - rel - 0.5) / 1.5;
                } else {
                    trailingU = (v - rel) / (m + 1.0);
                }
            } else if (tail < 0.999 && margin == 1 && page == numberOfPages_ - 1) {
                trailingU = v - rel;
            } else {
                trailingU = (v - rel) / (m + 1.0);
            }
            u = std::min(u, trailingU);
        }

        return solveIndicatorTransformCurve(u);
    }

    bool hasActiveInProcessAnimations() const {
        if (isScrubbing_ || displayedPagePosition_.animating || scrubProgress_.animating ||
            contentScale_.animating || platterAlpha_.animating) {
            return true;
        }
        for (const auto &[page, ramp] : indicatorExpandProgress_) {
            (void)page;
            if (ramp.animating) {
                return true;
            }
        }
        return false;
    }

    void requestAnimationTick(PageControl &control) {
        if (!lastAnimationTimestamp_.has_value()) {
            if (const auto dispatcher = EventDispatcher::eventDispatcherForView(control);
                dispatcher && dispatcher->currentTime() > 0.0) {
                lastAnimationTimestamp_ = dispatcher->currentTime();
            }
        }
        control.setNeedsAnimationUpdate();
    }

    void syncPlatterMaterial(PageControl &control, bool animated) {
        if (!backgroundView_) {
            return;
        }
        const auto resolved = resolvedVisualEffect();
        auto glassEffect = std::dynamic_pointer_cast<GlassEffect>(resolved);
        hasGlassBackground_ = (glassEffect != nullptr);

        if (hasGlassBackground_) {
            glassEffect->setInteractive(true);
            platterAlpha_.setImmediate(1.0);
            backgroundView_->setAlpha(1.0);
            const std::shared_ptr<const VisualEffect> targetEffect =
                isPlatterExpanded_ ? std::static_pointer_cast<const VisualEffect>(glassEffect) : nullptr;
            if (animated && hasCompletedInitialLayout_) {
                View::animateSpring(
                    platterSpringResponse,
                    0.0,
                    0.0,
                    0.0,
                    AnimationOptions(AnimationCurve::EaseInOut, 1, false, true, true, true),
                    [this, targetEffect] { backgroundView_->setEffect(targetEffect); }
                );
            } else {
                View::performWithoutAnimation([this, targetEffect] {
                    backgroundView_->setEffect(targetEffect);
                });
            }
            return;
        }

        View::performWithoutAnimation([this, &resolved] { backgroundView_->setEffect(resolved); });
        const double targetAlpha = isPlatterExpanded_ ? 1.0 : 0.0;
        if (animated && hasCompletedInitialLayout_) {
            platterAlpha_.setTarget(targetAlpha);
            requestAnimationTick(control);
        } else {
            platterAlpha_.setImmediate(targetAlpha);
            backgroundView_->setAlpha(targetAlpha);
        }
    }

    void setPlatterExpanded(PageControl &control, bool expanded, bool animated) {
        if (isPlatterExpanded_ == expanded && backgroundView_) {
            return;
        }
        isPlatterExpanded_ = expanded;
        syncPlatterMaterial(control, animated);
        control.setNeedsLayout();
    }

    // Minimal -> never expanded; Prominent -> always expanded; Automatic -> expanded only while scrubbing.
    void updateCurrentPlatterMode(PageControl &control, bool animated) {
        bool shouldExpand = false;
        switch (backgroundStyle_) {
            case PageControlBackgroundStyle::Minimal:
                shouldExpand = false;
                break;
            case PageControlBackgroundStyle::Prominent:
                shouldExpand = true;
                break;
            case PageControlBackgroundStyle::Automatic:
                shouldExpand = isScrubbing_;
                break;
        }
        setPlatterExpanded(control, shouldExpand, animated);
    }

    void setDisplayedPage(PageControl &control, int targetPage, bool animated, bool discrete) {
        if (numberOfPages_ <= 0 || targetPage < 0) {
            displayedPage_ = -1;
            displayedPagePosition_.setImmediate(0.0);
            indicatorExpandProgress_.clear();
            control.setNeedsLayout();
            return;
        }

        const int clampedTarget = std::clamp(targetPage, 0, numberOfPages_ - 1);
        const int previousDisplayed = displayedPage_;
        displayedPage_ = clampedTarget;

        if (!animated || !hasCompletedInitialLayout_) {
            displayedPagePosition_.setImmediate(static_cast<double>(clampedTarget));
            for (auto &[page, ramp] : indicatorExpandProgress_) {
                ramp.setImmediate(page == clampedTarget ? 1.0 : 0.0);
            }
            indicatorExpandProgress_[clampedTarget].setImmediate(1.0);
            control.setNeedsLayout();
            return;
        }

        displayedPagePosition_.setTarget(static_cast<double>(clampedTarget));
        const double fadeOut = discrete ? discreteFadeOutDuration : programmaticFadeOutDuration;
        if (previousDisplayed >= 0 && previousDisplayed != clampedTarget) {
            auto &prevRamp = indicatorExpandProgress_[previousDisplayed];
            if (!prevRamp.animating && prevRamp.value <= 0.0) {
                prevRamp.setImmediate(1.0);
            }
            prevRamp.animateTo(0.0, fadeOut);
        }
        for (auto &[page, ramp] : indicatorExpandProgress_) {
            if (page != clampedTarget && page != previousDisplayed && ramp.target > 0.0) {
                ramp.animateTo(0.0, fadeOut);
            }
        }
        indicatorExpandProgress_[clampedTarget].animateTo(1.0, activeFadeInDuration);
        requestAnimationTick(control);
        control.setNeedsLayout();
    }

    struct IndicatorGeometry {
        int page = 0;
        double centerAlong = 0.0;
        double slotAlong = 0.0;
    };

    std::vector<IndicatorGeometry> currentVisibleGeometries(const PageControl &control) const {
        std::vector<IndicatorGeometry> result;
        if (numberOfPages_ <= 0 || !contentView_) {
            return result;
        }
        const auto traits = control.traitCollection();
        const auto symbolConfig = symbolConfigurationForTraits(traits);
        const auto defaultSymbol = defaultIndicatorSymbol(symbolConfig);
        const auto resolved = resolvedDirection(control);
        const bool vertical = isVerticalDirection(resolved);
        const bool reversed = isReversedDirection(resolved);
        const double spacing = indicatorSpacing(traits);

        std::vector<double> runOffsets(static_cast<size_t>(numberOfPages_), 0.0);
        std::vector<double> slotLengths(static_cast<size_t>(numberOfPages_), 0.0);
        double cursor = 0.0;
        for (int i = 0; i < numberOfPages_; ++i) {
            const auto metrics = metricsForPage(i, traits, symbolConfig, defaultSymbol);
            const double len = slotAlongLength(metrics, vertical);
            runOffsets[static_cast<size_t>(i)] = cursor;
            slotLengths[static_cast<size_t>(i)] = len;
            cursor += len + spacing;
        }

        const int sFloor =
            std::clamp(static_cast<int>(std::floor(continuousStartIndex_)), 0, numberOfPages_ - 1);
        const double sFrac = continuousStartIndex_ - static_cast<double>(sFloor);
        double windowRunStart = runOffsets[static_cast<size_t>(sFloor)];
        if (sFloor + 1 < numberOfPages_) {
            windowRunStart += sFrac * (runOffsets[static_cast<size_t>(sFloor + 1)] - windowRunStart);
        }

        const double paddingLead =
            backgroundStyle_ != PageControlBackgroundStyle::Minimal ? platterAlongInset : 0.0;
        const ipr::Size contentSize = contentView_->bounds().size;
        const double contentAlong = vertical ? contentSize.height : contentSize.width;

        result.reserve(static_cast<size_t>(numberOfPages_));
        for (int i = 0; i < numberOfPages_; ++i) {
            const double len = slotLengths[static_cast<size_t>(i)];
            const double runCenter = runOffsets[static_cast<size_t>(i)] + len * 0.5;
            const double relativeCenter = runCenter - windowRunStart;
            const double centerAlong =
                reversed ? (contentAlong - paddingLead - relativeCenter) : (paddingLead + relativeCenter);
            result.push_back({i, centerAlong, len});
        }
        return result;
    }

    int preciseIndicatorPageForAlongCoord(const PageControl &control, double alongCoord) const {
        if (numberOfPages_ <= 0) {
            return -1;
        }
        const auto geometries = currentVisibleGeometries(control);
        if (geometries.empty()) {
            return -1;
        }
        const int visibleCount = visibleIndicatorCount_ > 0
                                     ? visibleIndicatorCount_
                                     : std::min(numberOfPages_, maxVisibleIndicators());
        const int firstPage = std::clamp(
            static_cast<int>(std::round(continuousStartIndex_)), 0, std::max(0, numberOfPages_ - 1)
        );
        const int lastPage = std::min(numberOfPages_ - 1, firstPage + std::max(1, visibleCount) - 1);
        const double spacing = indicatorSpacing(control.traitCollection());

        int bestPage = firstPage;
        double bestDistance = std::numeric_limits<double>::infinity();
        for (int page = firstPage; page <= lastPage; ++page) {
            const auto &geom = geometries[static_cast<size_t>(page)];
            const double halfSlot = (geom.slotAlong + spacing) * 0.5;
            const double dist = std::abs(alongCoord - geom.centerAlong);
            if (dist <= halfSlot) {
                return page;
            }
            if (dist < bestDistance) {
                bestDistance = dist;
                bestPage = page;
            }
        }
        return bestPage;
    }

    void resetSuccessiveTapInfo() {
        previousMoveDirection_ = 0;
        previousTouchLocation_ = 0.0;
        if (successiveTapResetTimer_) {
            successiveTapResetTimer_->invalidate();
            successiveTapResetTimer_.reset();
        }
    }

    void playInteractiveStepFeedback(
        const PageControl &control, bool isJogged, std::optional<ipr::Point> locationInControl
    ) {
        if (!isScrubbing_) {
            return;
        }
        const int visibleCount = visibleIndicatorCount_ > 0
                                     ? visibleIndicatorCount_
                                     : std::min(numberOfPages_, maxVisibleIndicators());
        const bool hasOverflow = (numberOfPages_ != visibleCount);
        const bool atTerminal = (currentPage_ == 0 || currentPage_ == numberOfPages_ - 1);

        if (hasOverflow && atTerminal) {
            if (joggingFeedback_) {
                if (locationInControl.has_value()) {
                    joggingFeedback_->impactOccurred(1.0, *locationInControl);
                } else {
                    joggingFeedback_->impactOccurred(1.0);
                }
            }
            return;
        }
        if (hasOverflow && isJogged) {
            if (joggingFeedback_) {
                if (locationInControl.has_value()) {
                    joggingFeedback_->impactOccurred(0.45, *locationInControl);
                } else {
                    joggingFeedback_->impactOccurred(0.45);
                }
            }
            return;
        }
        if (selectionFeedback_) {
            if (locationInControl.has_value()) {
                selectionFeedback_->selectionChanged(*locationInControl);
            } else {
                selectionFeedback_->selectionChanged();
            }
        }
    }

    bool setInteractivePage(
        PageControl &control,
        int targetPage,
        bool discrete,
        bool isJogged,
        std::optional<ipr::Point> locationInControl,
        std::function<void()> emitChanged
    ) {
        if (numberOfPages_ <= 0) {
            return false;
        }
        const int clamped = std::clamp(targetPage, 0, numberOfPages_ - 1);
        if (clamped == currentPage_) {
            return false;
        }
        currentPage_ = clamped;
        setDisplayedPage(control, clamped, true, discrete);
        playInteractiveStepFeedback(control, isJogged, locationInControl);
        emitChanged();
        return true;
    }

    void setScrubbing(PageControl &control, bool scrubbing) {
        if (isScrubbing_ == scrubbing) {
            return;
        }
        isScrubbing_ = scrubbing;
        interactionState_ =
            scrubbing ? PageControlInteractionState::Continuous : PageControlInteractionState::None;
        updateCurrentPlatterMode(control, true);

        const double targetScrub = scrubbing ? 1.0 : 0.0;
        const bool allowsContentScale =
            backgroundStyle_ != PageControlBackgroundStyle::Automatic && !hasGlassBackground_;
        const double targetScale = (scrubbing && allowsContentScale) ? scrubContentActiveScale : 1.0;

        if (hasCompletedInitialLayout_) {
            scrubProgress_.setTarget(targetScrub);
            contentScale_.setTarget(targetScale);
            requestAnimationTick(control);
        } else {
            scrubProgress_.setImmediate(targetScrub);
            contentScale_.setImmediate(targetScale);
        }
        if (!scrubbing) {
            joggingDistance_ = 0.0;
            panDistance_ = 0.0;
            didScrubPastInitialThreshold_ = false;
            jogTickCounter_ = 0;
        }
        control.setNeedsLayout();
    }

    void evaluateScrubAtPosition(
        PageControl &control,
        bool allowOverflowJogStep,
        double frameRate,
        std::optional<ipr::Point> locationInControl,
        std::function<void()> emitChanged
    ) {
        if (!isScrubbing_ || numberOfPages_ <= 1) {
            return;
        }

        const auto geometries = currentVisibleGeometries(control);
        if (geometries.empty()) {
            return;
        }

        const int visibleCount = visibleIndicatorCount_ > 0
                                     ? visibleIndicatorCount_
                                     : std::min(numberOfPages_, maxVisibleIndicators());
        const int firstVisible =
            std::clamp(static_cast<int>(std::round(continuousStartIndex_)), 0, numberOfPages_ - 1);
        const int lastVisible = std::min(numberOfPages_ - 1, firstVisible + std::max(1, visibleCount) - 1);

        const double edgeCoordA = geometries[static_cast<size_t>(firstVisible)].centerAlong;
        const double edgeCoordB = geometries[static_cast<size_t>(lastVisible)].centerAlong;
        const double minScrubCoord = std::min(edgeCoordA, edgeCoordB);
        const double maxScrubCoord = std::max(edgeCoordA, edgeCoordB);

        const double unconstrained = scrubStartIndicatorContentCoord_ + panDistance_;

        if (hasGlassBackground_ || numberOfPages_ <= visibleCount) {
            joggingDistance_ = 0.0;
        } else if (unconstrained < minScrubCoord) {
            const double excess = minScrubCoord - unconstrained;
            joggingDistance_ =
                -(scrubHyperExtenderMaxDistance * excess) / (scrubHyperExtenderMaxDistance + excess);
        } else if (unconstrained > maxScrubCoord) {
            const double excess = unconstrained - maxScrubCoord;
            joggingDistance_ =
                (scrubHyperExtenderMaxDistance * excess) / (scrubHyperExtenderMaxDistance + excess);
        } else {
            joggingDistance_ = 0.0;
        }

        // Initial 16.0 pt movement deadband.
        if (!didScrubPastInitialThreshold_) {
            if (std::abs(panDistance_) <= scrubInitialDeadband) {
                control.setNeedsLayout();
                return;
            }
            didScrubPastInitialThreshold_ = true;
        }

        const double bounded = std::clamp(unconstrained, minScrubCoord, maxScrubCoord);
        const int mappedPage = preciseIndicatorPageForAlongCoord(control, bounded);
        const int margin = std::clamp((visibleCount - 2) / 2, 0, 2);
        const bool hasOverflow = (numberOfPages_ > visibleCount);
        const auto resolved = resolvedDirection(control);
        const bool reversed = isReversedDirection(resolved);

        if (hasOverflow) {
            const double spacing = std::max(1.0, indicatorSpacing(control.traitCollection()));
            const double slotPitch = geometries[static_cast<size_t>(firstVisible)].slotAlong + spacing;
            const double lowJogThreshold = minScrubCoord + static_cast<double>(margin) * slotPitch * 0.5;
            const double highJogThreshold = maxScrubCoord - static_cast<double>(margin) * slotPitch * 0.5;

            int jogPageDelta = 0;
            double overshootSlots = 0.0;
            if (unconstrained < lowJogThreshold) {
                jogPageDelta = reversed ? +1 : -1;
                overshootSlots = (lowJogThreshold - unconstrained) / slotPitch;
            } else if (unconstrained > highJogThreshold) {
                jogPageDelta = reversed ? -1 : +1;
                overshootSlots = (unconstrained - highJogThreshold) / slotPitch;
            }

            if (jogPageDelta != 0) {
                const bool canJogFurther = (jogPageDelta < 0 && currentPage_ > 0) ||
                                           (jogPageDelta > 0 && currentPage_ < numberOfPages_ - 1);
                if (canJogFurther && allowOverflowJogStep) {
                    const double m = static_cast<double>(margin);
                    const double exponent = std::min(m + 3.5, overshootSlots + m);
                    const int tickThreshold =
                        std::max(1, static_cast<int>(frameRate / std::pow(1.6, exponent)));
                    ++jogTickCounter_;
                    if (jogTickCounter_ >= tickThreshold) {
                        jogTickCounter_ = 0;
                        setInteractivePage(
                            control,
                            currentPage_ + jogPageDelta,
                            false,
                            true,
                            locationInControl,
                            std::move(emitChanged)
                        );
                    }
                    control.setNeedsLayout();
                    return;
                }
            } else {
                jogTickCounter_ = 0;
            }
        }

        if (mappedPage >= 0 && mappedPage != currentPage_) {
            setInteractivePage(control, mappedPage, false, false, locationInControl, std::move(emitChanged));
        }
        control.setNeedsLayout();
    }
};

PageControl::PageControl() : storage_(std::make_unique<Storage>()) {
    layer()->setName("PageControl");
}

PageControl::~PageControl() {
    if (storage_ && storage_->successiveTapResetTimer_) {
        storage_->successiveTapResetTimer_->invalidate();
    }
}

void PageControl::ensurePrepared() {
    if (storage_->prepared_) {
        return;
    }
    const auto self = std::static_pointer_cast<PageControl>(Responder::weak_from_this().lock());
    if (!self) {
        return;
    }
    storage_->prepared_ = true;

    storage_->contentView_ = std::make_shared<View>();
    storage_->contentView_->setUserInteractionEnabled(false);
    storage_->contentView_->layer()->setName("PageControlContentView");
    storage_->contentView_->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
    addSubview(storage_->contentView_);

    storage_->backgroundView_ = std::make_shared<VisualEffectView>();
    storage_->backgroundView_->setUserInteractionEnabled(false);
    storage_->backgroundView_->layer()->setName("PageControlPlatterView");
    storage_->contentView_->insertSubview(storage_->backgroundView_, 0);

    storage_->indicatorContentView_ = std::make_shared<View>();
    storage_->indicatorContentView_->setUserInteractionEnabled(false);
    storage_->indicatorContentView_->layer()->setName("PageControlIndicatorContentView");
    storage_->contentView_->addSubview(storage_->indicatorContentView_);

    storage_->tapRecognizer_ = std::make_shared<TapGestureRecognizer>(1);
    storage_->tapRecognizer_->setCancelsTouchesInView(false);
    storage_->tapRecognizer_->addTarget(self, &PageControl::didTapPageControl);
    addGestureRecognizer(storage_->tapRecognizer_);

    storage_->scrubRecognizer_ = std::make_shared<LongPressGestureRecognizer>(scrubLongPressMinimumDuration);
    storage_->scrubRecognizer_->setAllowableMovement(std::numeric_limits<double>::max());
    storage_->scrubRecognizer_->setCancelsTouchesInView(false);
    std::weak_ptr<PageControl> weakSelf = self;
    storage_->scrubRecognizer_->setShouldBegin([weakSelf] {
        const auto strong = weakSelf.lock();
        return strong && strong->isEnabled() && strong->isUserInteractionEnabled() &&
               strong->allowsContinuousInteraction() && strong->numberOfPages() > 0;
    });
    storage_->scrubRecognizer_->addTarget(self, &PageControl::didScrubPageControl);
    addGestureRecognizer(storage_->scrubRecognizer_);

    storage_->selectionFeedback_ = SelectionFeedbackGenerator::create(self);
    storage_->joggingFeedback_ = ImpactFeedbackGenerator::create(ImpactFeedbackStyle::Light, self);

    storage_->updateCurrentPlatterMode(*this, false);
    storage_->syncPlatterMaterial(*this, false);
    if (storage_->numberOfPages_ > 0) {
        storage_->setDisplayedPage(*this, storage_->currentPage_, false, false);
    }
}

int PageControl::numberOfPages() const {
    return storage_->numberOfPages_;
}

void PageControl::setNumberOfPages(int pages) {
    ensurePrepared();
    const int clampedPages = std::max(0, pages);
    if (storage_->numberOfPages_ == clampedPages) {
        if (storage_->hidesForSinglePage_) {
            setHidden(clampedPages < 2);
        }
        return;
    }

    storage_->numberOfPages_ = clampedPages;
    std::erase_if(storage_->customIndicatorImages_, [clampedPages](const auto &entry) {
        return entry.first < 0 || entry.first >= clampedPages;
    });
    std::erase_if(storage_->customCurrentPageIndicatorImages_, [clampedPages](const auto &entry) {
        return entry.first < 0 || entry.first >= clampedPages;
    });
    std::erase_if(storage_->indicatorExpandProgress_, [clampedPages](const auto &entry) {
        return entry.first < 0 || entry.first >= clampedPages;
    });

    updateCurrentPage(storage_->currentPage_, false);
    if (clampedPages < 1) {
        storage_->setDisplayedPage(*this, -1, false, false);
        storage_->continuousStartIndex_ = 0.0;
        storage_->visibleIndicatorCount_ = 0;
    } else {
        storage_->setDisplayedPage(*this, storage_->currentPage_, false, false);
    }

    if (storage_->hidesForSinglePage_) {
        setHidden(clampedPages < 2);
    }
    storage_->resetSuccessiveTapInfo();
    setNeedsLayout();
}

int PageControl::currentPage() const {
    return storage_->currentPage_;
}

// Never emits ValueChanged.
void PageControl::setCurrentPage(int page) {
    ensurePrepared();
    updateCurrentPage(page, true);
}

void PageControl::updateCurrentPage(int page, bool updateDisplayImmediately) {
    const int upperBound = std::max(0, storage_->numberOfPages_ - 1);
    const int clamped = std::clamp(page, 0, upperBound);
    storage_->currentPage_ = clamped;
    if (updateDisplayImmediately) {
        if (storage_->numberOfPages_ < 1) {
            storage_->setDisplayedPage(*this, -1, false, false);
        } else {
            storage_->setDisplayedPage(*this, clamped, storage_->hasCompletedInitialLayout_, false);
        }
    }
}

bool PageControl::hidesForSinglePage() const {
    return storage_->hidesForSinglePage_;
}

void PageControl::setHidesForSinglePage(bool hides) {
    storage_->hidesForSinglePage_ = hides;
    if (storage_->numberOfPages_ <= 1) {
        setHidden(hides);
    }
}

PageControlBackgroundStyle PageControl::backgroundStyle() const {
    return storage_->backgroundStyle_;
}

void PageControl::setBackgroundStyle(PageControlBackgroundStyle style) {
    ensurePrepared();
    if (storage_->backgroundStyle_ == style) {
        return;
    }
    storage_->backgroundStyle_ = style;
    storage_->updateCurrentPlatterMode(*this, storage_->hasCompletedInitialLayout_);
    setNeedsLayout();
}

PageControlDirection PageControl::direction() const {
    return storage_->direction_;
}

void PageControl::setDirection(PageControlDirection direction) {
    ensurePrepared();
    if (storage_->direction_ == direction) {
        return;
    }
    storage_->direction_ = direction;
    storage_->resetSuccessiveTapInfo();
    setNeedsLayout();
}

bool PageControl::isVertical() const {
    return storage_->direction_ == PageControlDirection::TopToBottom ||
           storage_->direction_ == PageControlDirection::BottomToTop;
}

PageControlInteractionState PageControl::interactionState() const {
    return storage_->interactionState_;
}

bool PageControl::allowsContinuousInteraction() const {
    return storage_->allowsContinuousInteraction_;
}

void PageControl::setAllowsContinuousInteraction(bool allows) {
    ensurePrepared();
    if (storage_->allowsContinuousInteraction_ == allows) {
        return;
    }
    storage_->allowsContinuousInteraction_ = allows;
    if (!allows && storage_->isScrubbing_) {
        storage_->setScrubbing(*this, false);
    }
}

const std::optional<Color> &PageControl::pageIndicatorTintColor() const {
    return storage_->pageIndicatorTintColor_;
}

void PageControl::setPageIndicatorTintColor(std::optional<Color> color) {
    ensurePrepared();
    if (storage_->pageIndicatorTintColor_ == color) {
        return;
    }
    storage_->pageIndicatorTintColor_ = std::move(color);
    setNeedsLayout();
}

const std::optional<Color> &PageControl::currentPageIndicatorTintColor() const {
    return storage_->currentPageIndicatorTintColor_;
}

void PageControl::setCurrentPageIndicatorTintColor(std::optional<Color> color) {
    ensurePrepared();
    if (storage_->currentPageIndicatorTintColor_ == color) {
        return;
    }
    storage_->currentPageIndicatorTintColor_ = std::move(color);
    setNeedsLayout();
}

std::shared_ptr<const Image> PageControl::preferredIndicatorImage() const {
    return storage_->preferredIndicatorImage_;
}

void PageControl::setPreferredIndicatorImage(std::shared_ptr<const Image> image) {
    ensurePrepared();
    if (storage_->preferredIndicatorImage_ == image) {
        return;
    }
    storage_->preferredIndicatorImage_ = std::move(image);
    setNeedsLayout();
}

std::shared_ptr<const Image> PageControl::indicatorImageForPage(int page) const {
    if (page < 0 || page >= storage_->numberOfPages_) {
        throw std::out_of_range("PageControl::indicatorImageForPage page index out of bounds");
    }
    const auto it = storage_->customIndicatorImages_.find(page);
    return it != storage_->customIndicatorImages_.end() ? it->second : nullptr;
}

void PageControl::setIndicatorImage(std::shared_ptr<const Image> image, int page) {
    if (page < 0 || page >= storage_->numberOfPages_) {
        throw std::out_of_range("PageControl::setIndicatorImage page index out of bounds");
    }
    ensurePrepared();
    if (image) {
        storage_->customIndicatorImages_[page] = std::move(image);
    } else {
        storage_->customIndicatorImages_.erase(page);
    }
    setNeedsLayout();
}

std::shared_ptr<const Image> PageControl::preferredCurrentPageIndicatorImage() const {
    return storage_->preferredCurrentPageIndicatorImage_;
}

void PageControl::setPreferredCurrentPageIndicatorImage(std::shared_ptr<const Image> image) {
    ensurePrepared();
    if (storage_->preferredCurrentPageIndicatorImage_ == image) {
        return;
    }
    storage_->preferredCurrentPageIndicatorImage_ = std::move(image);
    setNeedsLayout();
}

std::shared_ptr<const Image> PageControl::currentPageIndicatorImageForPage(int page) const {
    if (page < 0 || page >= storage_->numberOfPages_) {
        throw std::out_of_range("PageControl::currentPageIndicatorImageForPage page index out of bounds");
    }
    const auto it = storage_->customCurrentPageIndicatorImages_.find(page);
    return it != storage_->customCurrentPageIndicatorImages_.end() ? it->second : nullptr;
}

void PageControl::setCurrentPageIndicatorImage(std::shared_ptr<const Image> image, int page) {
    if (page < 0 || page >= storage_->numberOfPages_) {
        throw std::out_of_range("PageControl::setCurrentPageIndicatorImage page index out of bounds");
    }
    ensurePrepared();
    if (image) {
        storage_->customCurrentPageIndicatorImages_[page] = std::move(image);
    } else {
        storage_->customCurrentPageIndicatorImages_.erase(page);
    }
    setNeedsLayout();
}

std::shared_ptr<VisualEffect> PageControl::platterEffect() const {
    return storage_->resolvedVisualEffect();
}

void PageControl::setPlatterEffect(std::shared_ptr<const VisualEffect> effect) {
    ensurePrepared();
    storage_->platterEffect_ = effect ? effect->clone() : nullptr;
    storage_->syncPlatterMaterial(*this, storage_->hasCompletedInitialLayout_);
    if (storage_->hasGlassBackground_ && storage_->contentScale_.target != 1.0) {
        storage_->contentScale_.setTarget(1.0);
        storage_->requestAnimationTick(*this);
    }
    setNeedsLayout();
}

ipr::Size PageControl::sizeForNumberOfPages(int pageCount) const {
    if (pageCount < 0) {
        throw std::invalid_argument("PageControl::sizeForNumberOfPages requires a non-negative page count");
    }
    const_cast<PageControl *>(this)->ensurePrepared();

    const auto &traits = traitCollection();
    const auto symbolConfig = symbolConfigurationForTraits(traits);
    const auto defaultSymbol = storage_->defaultIndicatorSymbol(symbolConfig);
    const bool vertical = isVerticalDirection(storage_->resolvedDirection(*this));
    const double spacing = storage_->indicatorSpacing(traits);

    double alongLength = 0.0;
    double crossLength = 0.0;
    for (int i = 0; i < pageCount; ++i) {
        const auto metrics = storage_->metricsForPage(i, traits, symbolConfig, defaultSymbol);
        alongLength += storage_->slotAlongLength(metrics, vertical);
        crossLength = std::max(crossLength, storage_->slotCrossLength(metrics, vertical));
    }
    if (pageCount > 1) {
        alongLength += static_cast<double>(pageCount - 1) * spacing;
    }

    if (storage_->backgroundStyle_ != PageControlBackgroundStyle::Minimal) {
        alongLength += platterAlongInset * 2.0;
        crossLength += platterCrossInset * 2.0;
    }

    return vertical ? ipr::Size{crossLength, alongLength} : ipr::Size{alongLength, crossLength};
}

ipr::Size PageControl::sizeThatFits(ipr::Size availableSize) const {
    const_cast<PageControl *>(this)->ensurePrepared();
    if (storage_->numberOfPages_ <= 0) {
        return {0.0, 0.0};
    }

    const auto &traits = traitCollection();
    const double scale = effectiveDisplayScale(traits);
    const auto symbolConfig = symbolConfigurationForTraits(traits);
    const auto defaultSymbol = storage_->defaultIndicatorSymbol(symbolConfig);
    const bool vertical = isVerticalDirection(storage_->resolvedDirection(*this));
    const double spacing = storage_->indicatorSpacing(traits);
    const double alongPadding =
        storage_->backgroundStyle_ != PageControlBackgroundStyle::Minimal ? platterAlongInset * 2.0 : 0.0;
    const double crossPadding =
        storage_->backgroundStyle_ != PageControlBackgroundStyle::Minimal ? platterCrossInset * 2.0 : 0.0;

    std::vector<PageImageMetrics> pageMetrics;
    pageMetrics.reserve(static_cast<size_t>(storage_->numberOfPages_));
    for (int i = 0; i < storage_->numberOfPages_; ++i) {
        pageMetrics.push_back(storage_->metricsForPage(i, traits, symbolConfig, defaultSymbol));
    }

    const int maxCap = storage_->maxVisibleIndicators();
    const double proposedAlong = vertical ? availableSize.height : availableSize.width;
    int fittingCount = std::min(storage_->numberOfPages_, maxCap);

    if (std::isfinite(proposedAlong) && proposedAlong > 0.0) {
        const auto defaultMetrics = storage_->metricsForPage(-1, traits, symbolConfig, defaultSymbol);
        const double defaultDotAlong = storage_->slotAlongLength(defaultMetrics, vertical);
        const double minAlongFloor = static_cast<double>(minimumFittingIndicatorFloor) * defaultDotAlong +
                                     static_cast<double>(minimumFittingIndicatorFloor - 1) * spacing +
                                     alongPadding;
        const double clampedProposed = std::max(proposedAlong, minAlongFloor);
        const double availableContentLength = std::ceil(std::max(0.0, clampedProposed - alongPadding));
        fittingCount = storage_->visibleCountFittingContentLength(
            availableContentLength, maxCap, pageMetrics, spacing, vertical
        );
    }

    const int startIndex = std::clamp(
        static_cast<int>(std::floor(storage_->continuousStartIndex_)),
        0,
        std::max(0, storage_->numberOfPages_ - fittingCount)
    );
    double alongLength = 0.0;
    double crossLength = 0.0;
    for (int idx = 0; idx < fittingCount; ++idx) {
        const auto &metrics = pageMetrics[static_cast<size_t>(startIndex + idx)];
        alongLength += storage_->slotAlongLength(metrics, vertical);
        crossLength = std::max(crossLength, storage_->slotCrossLength(metrics, vertical));
    }
    if (fittingCount > 1) {
        alongLength += static_cast<double>(fittingCount - 1) * spacing;
    }
    alongLength = ceilToScale(alongLength + alongPadding, scale);
    crossLength = ceilToScale(crossLength + crossPadding, scale);

    return vertical ? ipr::Size{crossLength, alongLength} : ipr::Size{alongLength, crossLength};
}

std::shared_ptr<View> PageControl::hitTest(ipr::Point point) {
    ensurePrepared();
    return Control::hitTest(point);
}

bool PageControl::gestureRecognizerShouldBegin(const GestureRecognizer &gestureRecognizer) {
    ensurePrepared();
    if (gestureRecognizer.view().get() == this) {
        return Control::gestureRecognizerShouldBegin(gestureRecognizer);
    }
    if (storage_->isScrubbing_) {
        return false;
    }
    if (!isEnabled() || !isUserInteractionEnabled() || storage_->numberOfPages_ <= 1) {
        return Control::gestureRecognizerShouldBegin(gestureRecognizer);
    }
    if (gestureRecognizer.isGestureType(GestureType::Tap)) {
        const auto *tap = dynamic_cast<const TapGestureRecognizer *>(&gestureRecognizer);
        if (tap && tap->numberOfTouchesRequired() == 1 && tap->numberOfTapsRequired() == 1) {
            return false;
        }
    }
    const auto *pan = dynamic_cast<const PanGestureRecognizer *>(&gestureRecognizer);
    if (gestureRecognizer.isGestureType(GestureType::Pan) && pan && pan->minimumNumberOfTouches() <= 1 &&
        allowsContinuousInteraction()) {
        const auto self = std::static_pointer_cast<View>(shared_from_this());
        auto movement = pan->translationInView(self).value_or(ipr::Point{});
        if (movement.x == 0.0 && movement.y == 0.0) {
            movement = pan->velocityInView(self).value_or(ipr::Point{});
        }
        const bool alongPrimaryAxis = isVertical() ? (std::abs(movement.y) > std::abs(movement.x))
                                                   : (std::abs(movement.x) > std::abs(movement.y));
        if (alongPrimaryAxis) {
            return false;
        }
    }
    return Control::gestureRecognizerShouldBegin(gestureRecognizer);
}

void PageControl::touchesBegan(const Touches &touches, const Event &event) {
    if (!touches.empty() && touches.front()) {
        storage_->lastTouchKind_ = touches.front()->type();
    }
    Control::touchesBegan(touches, event);
}

void PageControl::setSemanticContentAttribute(SemanticContentAttribute attribute) {
    Control::setSemanticContentAttribute(attribute);
    storage_->resetSuccessiveTapInfo();
    setNeedsLayout();
}

void PageControl::traitCollectionDidChange(const TraitCollection &previous) {
    Control::traitCollectionDidChange(previous);
    if (previous != traitCollection()) {
        setNeedsLayout();
    }
}

void PageControl::didMoveToWindow() {
    Control::didMoveToWindow();
    ensurePrepared();
}

void PageControl::didMoveFromWindow(
    const std::shared_ptr<View> &fromWindow, const std::shared_ptr<View> &toWindow
) {
    Control::didMoveFromWindow(fromWindow, toWindow);
    if (!toWindow) {
        storage_->resetSuccessiveTapInfo();
        if (storage_->isScrubbing_) {
            storage_->setScrubbing(*this, false);
        }
    }
}

void PageControl::emitValueChanged() {
    sendActionsForEvents(ControlEvent::ValueChanged, nullptr);
}

void PageControl::didTapPageControl(TapGestureRecognizer &recognizer) {
    if (recognizer.state() != GestureState::Ended || !isEnabled() || !isUserInteractionEnabled() ||
        storage_->numberOfPages_ <= 1) {
        return;
    }
    layoutIfNeeded();
    if (!storage_->contentView_) {
        return;
    }

    const auto locInContent = recognizer.locationInView(storage_->contentView_);
    if (!locInContent.has_value()) {
        return;
    }

    const auto resolved = storage_->resolvedDirection(*this);
    const bool vertical = isVerticalDirection(resolved);
    const bool reversed = isReversedDirection(resolved);
    const double spacing = storage_->indicatorSpacing(traitCollection());

    double now = 0.0;
    std::shared_ptr<EventDispatcher> dispatcher = EventDispatcher::eventDispatcherForView(*this);
    if (dispatcher) {
        now = dispatcher->currentTime();
    }
    if (now - storage_->lastTapTimestamp_ >= successiveTapResetDelay) {
        storage_->previousMoveDirection_ = 0;
    }

    // Direct target-page tap for indirect pointer / mouse touches inside contentView.
    const bool isPointerTouch =
        storage_->lastTouchKind_ == PointerKind::Mouse || recognizer.buttonMask() != EventButtonMask::None;
    if (isPointerTouch && storage_->contentView_->pointInside(*locInContent)) {
        const double alongCoord = vertical ? locInContent->y : locInContent->x;
        const int targetPage = storage_->preciseIndicatorPageForAlongCoord(*this, alongCoord);
        if (targetPage >= 0 && targetPage < storage_->numberOfPages_) {
            storage_->resetSuccessiveTapInfo();
            storage_->interactionState_ = PageControlInteractionState::Discrete;
            const bool changed =
                storage_->setInteractivePage(*this, targetPage, true, false, std::nullopt, [this] {
                    emitValueChanged();
                });
            if (!changed && !storage_->displayedPagePosition_.animating) {
                storage_->interactionState_ = PageControlInteractionState::None;
            }
            return;
        }
    }

    // Two-page controls unconditionally toggle on finger tap.
    if (storage_->numberOfPages_ == 2) {
        const int targetPage = (storage_->currentPage_ == 0) ? 1 : 0;
        storage_->interactionState_ = PageControlInteractionState::Discrete;
        storage_->setInteractivePage(*this, targetPage, true, false, std::nullopt, [this] {
            emitValueChanged();
        });
        return;
    }

    const double tapAlong = vertical ? locInContent->y : locInContent->x;
    int moveDirection = 0;

    if (storage_->previousMoveDirection_ != 0 &&
        std::abs(tapAlong - storage_->previousTouchLocation_) <= spacing) {
        moveDirection = storage_->previousMoveDirection_;
    } else {
        const auto geometries = storage_->currentVisibleGeometries(*this);
        const int visibleCount = storage_->visibleIndicatorCount_ > 0
                                     ? storage_->visibleIndicatorCount_
                                     : std::min(storage_->numberOfPages_, storage_->maxVisibleIndicators());
        const int firstVisible = std::clamp(
            static_cast<int>(std::round(storage_->continuousStartIndex_)), 0, storage_->numberOfPages_ - 1
        );
        const int lastVisible =
            std::min(storage_->numberOfPages_ - 1, firstVisible + std::max(1, visibleCount) - 1);

        if (storage_->currentPage_ >= firstVisible && storage_->currentPage_ <= lastVisible &&
            static_cast<size_t>(storage_->currentPage_) < geometries.size()) {
            const auto &activeGeom = geometries[static_cast<size_t>(storage_->currentPage_)];
            const double activeStart = activeGeom.centerAlong - activeGeom.slotAlong * 0.5;
            const double activeEnd = activeGeom.centerAlong + activeGeom.slotAlong * 0.5;
            if (tapAlong >= activeStart && tapAlong <= activeEnd) {
                moveDirection = storage_->previousMoveDirection_;
            } else if (tapAlong > activeGeom.centerAlong) {
                moveDirection = reversed ? -1 : +1;
            } else {
                moveDirection = reversed ? +1 : -1;
            }
        } else {
            const ipr::Size contentSize = storage_->contentView_->bounds().size;
            const double contentCenter = (vertical ? contentSize.height : contentSize.width) * 0.5;
            if (tapAlong >= contentCenter) {
                moveDirection = reversed ? -1 : +1;
            } else {
                moveDirection = reversed ? +1 : -1;
            }
        }
    }

    storage_->previousTouchLocation_ = tapAlong;
    storage_->previousMoveDirection_ = moveDirection;
    storage_->lastTapTimestamp_ = now;

    if (storage_->successiveTapResetTimer_) {
        storage_->successiveTapResetTimer_->invalidate();
        storage_->successiveTapResetTimer_.reset();
    }
    if (dispatcher) {
        std::weak_ptr<PageControl> weakSelf =
            std::static_pointer_cast<PageControl>(Responder::weak_from_this().lock());
        storage_->successiveTapResetTimer_ =
            Timer::create(successiveTapResetDelay, false, [weakSelf](Timer &) {
                if (const auto self = weakSelf.lock()) {
                    self->storage_->resetSuccessiveTapInfo();
                }
            });
        dispatcher->addTimer(storage_->successiveTapResetTimer_);
    }

    if (moveDirection == 0) {
        return;
    }

    const int targetPage =
        std::clamp(storage_->currentPage_ + moveDirection, 0, storage_->numberOfPages_ - 1);
    storage_->interactionState_ = PageControlInteractionState::Discrete;
    const bool changed = storage_->setInteractivePage(*this, targetPage, true, false, std::nullopt, [this] {
        emitValueChanged();
    });
    if (!changed && !storage_->displayedPagePosition_.animating) {
        storage_->interactionState_ = PageControlInteractionState::None;
    }
}

void PageControl::didScrubPageControl(LongPressGestureRecognizer &recognizer) {
    const GestureState gestureState = recognizer.state();
    if (!storage_->contentView_) {
        return;
    }

    const auto self = std::static_pointer_cast<PageControl>(Responder::weak_from_this().lock());
    const auto locInSelf = self ? recognizer.locationInView(self) : std::nullopt;
    const auto locInContent = recognizer.locationInView(storage_->contentView_);
    const auto resolved = storage_->resolvedDirection(*this);
    const bool vertical = isVerticalDirection(resolved);
    const bool reversed = isReversedDirection(resolved);

    double timestamp = 0.0;
    int maxFps = 60;
    if (const auto dispatcher = EventDispatcher::eventDispatcherForView(*this)) {
        timestamp = dispatcher->currentTime();
    }
    if (const auto win = window()) {
        if (const auto scene = win->windowScene()) {
            maxFps = std::max(30, scene->maximumFramesPerSecond());
        }
    }

    if (gestureState == GestureState::Began) {
        if (!allowsContinuousInteraction() || storage_->numberOfPages_ <= 0) {
            return;
        }
        layoutIfNeeded();
        storage_->resetSuccessiveTapInfo();

        if (storage_->selectionFeedback_) {
            storage_->selectionFeedback_->activate();
        }
        if (storage_->joggingFeedback_) {
            storage_->joggingFeedback_->activate();
        }

        storage_->setScrubbing(*this, true);
        layoutIfNeeded();

        const auto geometries = storage_->currentVisibleGeometries(*this);
        const double controlAlong = locInSelf.has_value() ? (vertical ? locInSelf->y : locInSelf->x) : 0.0;
        storage_->scrubStartControlCoord_ = controlAlong;
        storage_->velocityIntegrator_.reset();
        storage_->lastScrubVelocity_ = {};
        if (locInSelf.has_value()) {
            storage_->lastScrubSampleInControl_ = *locInSelf;
            storage_->lastScrubVelocity_ =
                storage_->velocityIntegrator_.sample(*locInSelf, timestamp).velocity;
        }

        const bool isPointerTouch = storage_->lastTouchKind_ == PointerKind::Mouse ||
                                    recognizer.buttonMask() != EventButtonMask::None;
        if (isPointerTouch && locInContent.has_value() &&
            storage_->contentView_->pointInside(*locInContent)) {
            const double contentAlong = vertical ? locInContent->y : locInContent->x;
            storage_->scrubStartIndicatorContentCoord_ = contentAlong;
            storage_->didScrubPastInitialThreshold_ = true;
            const int pressedPage = storage_->preciseIndicatorPageForAlongCoord(*this, contentAlong);
            if (pressedPage >= 0) {
                storage_->setInteractivePage(*this, pressedPage, false, false, locInSelf, [this] {
                    emitValueChanged();
                });
            }
        } else if (
            storage_->currentPage_ >= 0 && static_cast<size_t>(storage_->currentPage_) < geometries.size()
        ) {
            storage_->scrubStartIndicatorContentCoord_ =
                geometries[static_cast<size_t>(storage_->currentPage_)].centerAlong;
        } else if (locInContent.has_value()) {
            storage_->scrubStartIndicatorContentCoord_ = vertical ? locInContent->y : locInContent->x;
        }
        storage_->requestAnimationTick(*this);
        return;
    }

    if (gestureState == GestureState::Changed) {
        if (!storage_->isScrubbing_) {
            return;
        }
        if (locInSelf.has_value()) {
            storage_->lastScrubSampleInControl_ = *locInSelf;
            storage_->lastScrubVelocity_ =
                storage_->velocityIntegrator_.sample(*locInSelf, timestamp).velocity;
            const double currentAlong = vertical ? locInSelf->y : locInSelf->x;
            storage_->panDistance_ = currentAlong - storage_->scrubStartControlCoord_;
        }
        storage_->evaluateScrubAtPosition(*this, false, static_cast<double>(maxFps), locInSelf, [this] {
            emitValueChanged();
        });
        storage_->requestAnimationTick(*this);
        return;
    }

    if (gestureState == GestureState::Ended || gestureState == GestureState::Cancelled) {
        if (!storage_->isScrubbing_) {
            return;
        }
        if (gestureState == GestureState::Ended && storage_->numberOfPages_ > 1) {
            if (locInSelf.has_value() && *locInSelf != storage_->lastScrubSampleInControl_) {
                storage_->lastScrubSampleInControl_ = *locInSelf;
                storage_->lastScrubVelocity_ =
                    storage_->velocityIntegrator_.sample(*locInSelf, timestamp).velocity;
            }
            if (storage_->velocityIntegrator_.hasVelocity()) {
                const double axisVelocity =
                    vertical ? storage_->lastScrubVelocity_.y : storage_->lastScrubVelocity_.x;
                if (std::abs(axisVelocity) > flickToEndVelocityThreshold) {
                    const bool positiveAxis = (axisVelocity > 0.0);
                    const int flickTarget = (positiveAxis != reversed) ? (storage_->numberOfPages_ - 1) : 0;
                    storage_->setInteractivePage(*this, flickTarget, false, false, locInSelf, [this] {
                        emitValueChanged();
                    });
                }
            }
        }

        storage_->setScrubbing(*this, false);
        if (storage_->selectionFeedback_ && storage_->selectionFeedback_->isActive()) {
            storage_->selectionFeedback_->deactivate();
        }
        if (storage_->joggingFeedback_ && storage_->joggingFeedback_->isActive()) {
            storage_->joggingFeedback_->deactivate();
        }
    }
}

void PageControl::layoutSubviews() {
    Control::layoutSubviews();
    ensurePrepared();
    storage_->hasCompletedInitialLayout_ = true;

    if (!storage_->contentView_ || !storage_->backgroundView_ || !storage_->indicatorContentView_) {
        return;
    }

    if (storage_->numberOfPages_ <= 0) {
        storage_->contentView_->setHidden(true);
        for (auto &[page, view] : storage_->activeIndicators_) {
            (void)page;
            view->setHidden(true);
            storage_->reusableIndicators_.push_back(std::move(view));
        }
        storage_->activeIndicators_.clear();
        return;
    }
    storage_->contentView_->setHidden(false);

    const auto &traits = traitCollection();
    const auto symbolConfig = symbolConfigurationForTraits(traits);
    const auto defaultSymbol = storage_->defaultIndicatorSymbol(symbolConfig);
    const auto resolved = storage_->resolvedDirection(*this);
    const bool vertical = isVerticalDirection(resolved);
    const bool reversed = isReversedDirection(resolved);
    const double spacing = storage_->indicatorSpacing(traits);
    const double alongInset =
        storage_->backgroundStyle_ != PageControlBackgroundStyle::Minimal ? platterAlongInset : 0.0;
    const double crossInset =
        storage_->backgroundStyle_ != PageControlBackgroundStyle::Minimal ? platterCrossInset : 0.0;

    std::vector<PageImageMetrics> pageMetrics;
    pageMetrics.reserve(static_cast<size_t>(storage_->numberOfPages_));
    std::vector<double> runOffsets(static_cast<size_t>(storage_->numberOfPages_), 0.0);
    double cursor = 0.0;
    double maxSlotCross = 0.0;
    for (int i = 0; i < storage_->numberOfPages_; ++i) {
        auto metrics = storage_->metricsForPage(i, traits, symbolConfig, defaultSymbol);
        runOffsets[static_cast<size_t>(i)] = cursor;
        cursor += storage_->slotAlongLength(metrics, vertical) + spacing;
        maxSlotCross = std::max(maxSlotCross, storage_->slotCrossLength(metrics, vertical));
        pageMetrics.push_back(std::move(metrics));
    }

    const ipr::Rect controlBounds = bounds();
    const double controlAlong = vertical ? controlBounds.size.height : controlBounds.size.width;
    const int maxCap = storage_->maxVisibleIndicators();
    int visibleCount = std::min(storage_->numberOfPages_, maxCap);
    if (controlAlong > alongInset * 2.0 + 1e-6) {
        visibleCount = storage_->visibleCountFittingContentLength(
            controlAlong - alongInset * 2.0, maxCap, pageMetrics, spacing, vertical
        );
    }
    storage_->visibleIndicatorCount_ = visibleCount;

    // Update sliding window _continuousStartIndex.
    if (storage_->numberOfPages_ <= visibleCount) {
        storage_->continuousStartIndex_ = 0.0;
    } else {
        const int margin = std::clamp((visibleCount - 2) / 2, 0, 2);
        const double m = static_cast<double>(margin);
        const double p = std::clamp(
            storage_->displayedPagePosition_.value, 0.0, static_cast<double>(storage_->numberOfPages_ - 1)
        );
        const double maxStart = static_cast<double>(storage_->numberOfPages_ - visibleCount);
        if (storage_->continuousStartIndex_ > p - m) {
            storage_->continuousStartIndex_ = std::max(0.0, p - m);
        }
        const double minStartForTrailing = p + m + 1.0 - static_cast<double>(visibleCount);
        if (storage_->continuousStartIndex_ < minStartForTrailing) {
            storage_->continuousStartIndex_ = std::min(maxStart, minStartForTrailing);
        }
        storage_->continuousStartIndex_ = std::clamp(storage_->continuousStartIndex_, 0.0, maxStart);
    }

    const int sFloor = std::clamp(
        static_cast<int>(std::floor(storage_->continuousStartIndex_)), 0, storage_->numberOfPages_ - 1
    );
    const double sFrac = storage_->continuousStartIndex_ - static_cast<double>(sFloor);
    double windowRunStart = runOffsets[static_cast<size_t>(sFloor)];
    if (sFloor + 1 < storage_->numberOfPages_) {
        windowRunStart += sFrac * (runOffsets[static_cast<size_t>(sFloor + 1)] - windowRunStart);
    }

    const auto windowLengthAt = [&](int startIdx) {
        const int clampedStart =
            std::clamp(startIdx, 0, std::max(0, storage_->numberOfPages_ - visibleCount));
        const int endIdx = std::min(storage_->numberOfPages_ - 1, clampedStart + visibleCount - 1);
        return (runOffsets[static_cast<size_t>(endIdx)] +
                storage_->slotAlongLength(pageMetrics[static_cast<size_t>(endIdx)], vertical)) -
               runOffsets[static_cast<size_t>(clampedStart)];
    };
    double windowRunLength = windowLengthAt(sFloor);
    if (sFrac > 1e-6 && sFloor + 1 <= storage_->numberOfPages_ - visibleCount) {
        windowRunLength += sFrac * (windowLengthAt(sFloor + 1) - windowRunLength);
    }

    const double contentAlong = windowRunLength + alongInset * 2.0;
    const double contentCross = maxSlotCross + crossInset * 2.0;
    const ipr::Size contentSize =
        vertical ? ipr::Size{contentCross, contentAlong} : ipr::Size{contentAlong, contentCross};

    const double jogOffset = (!storage_->hasGlassBackground_ && storage_->numberOfPages_ > visibleCount)
                                 ? (storage_->joggingDistance_ * storage_->scrubProgress_.value)
                                 : 0.0;

    const ipr::Point controlCenter{
        controlBounds.origin.x + controlBounds.size.width * 0.5 + (vertical ? 0.0 : jogOffset),
        controlBounds.origin.y + controlBounds.size.height * 0.5 + (vertical ? jogOffset : 0.0)
    };

    storage_->contentView_->setBounds({0.0, 0.0, contentSize.width, contentSize.height});
    storage_->contentView_->setCenter(controlCenter);
    storage_->contentView_->layer()->setCornerRadius(contentCross * 0.5);

    storage_->contentView_->setTransform(
        ipr::Transform3D::scale(storage_->contentScale_.value, storage_->contentScale_.value)
    );

    // Layout platter backgroundView with capsule continuous corner radius and rubberband stretch.
    storage_->backgroundView_->setBounds({0.0, 0.0, contentSize.width, contentSize.height});
    storage_->backgroundView_->setCenter({contentSize.width * 0.5, contentSize.height * 0.5});
    storage_->backgroundView_->setContinuousCornerRadius(contentCross * 0.5);
    if (!storage_->hasGlassBackground_) {
        storage_->backgroundView_->setAlpha(storage_->platterAlpha_.value);
    }

    ipr::Transform3D platterStretch;
    if (!storage_->hasGlassBackground_ && std::abs(jogOffset) > 1e-6) {
        const double absJog = std::abs(jogOffset);
        const double stretchAlong =
            1.0 + absJog * (scrubRubberbandStretchAlong / scrubHyperExtenderMaxDistance);
        const double shrinkCross =
            1.0 - absJog * (scrubRubberbandShrinkCross / scrubHyperExtenderMaxDistance);
        platterStretch.m11 = vertical ? shrinkCross : stretchAlong;
        platterStretch.m22 = vertical ? stretchAlong : shrinkCross;
    }
    storage_->backgroundView_->setTransform(platterStretch);

    storage_->indicatorContentView_->setFrame({0.0, 0.0, contentSize.width, contentSize.height});

    // Prepare reusable indicator views in [startIndex - 2, min(startIndex + visibleCount + 2, pages)).
    const int feedBegin = std::max(0, sFloor - 2);
    const int feedEnd = std::min(
        storage_->numberOfPages_,
        static_cast<int>(std::ceil(storage_->continuousStartIndex_)) + visibleCount + 2
    );

    for (auto it = storage_->activeIndicators_.begin(); it != storage_->activeIndicators_.end();) {
        if (it->first < feedBegin || it->first >= feedEnd) {
            it->second->setHidden(true);
            storage_->reusableIndicators_.push_back(std::move(it->second));
            it = storage_->activeIndicators_.erase(it);
        } else {
            ++it;
        }
    }

    const Color inactiveColor = storage_->indicatorColorForEnabled(false, traits);
    const Color activeColor = storage_->indicatorColorForEnabled(true, traits);

    for (int page = feedBegin; page < feedEnd; ++page) {
        std::shared_ptr<PageIndicatorView> indicatorView;
        if (const auto found = storage_->activeIndicators_.find(page);
            found != storage_->activeIndicators_.end()) {
            indicatorView = found->second;
        } else if (!storage_->reusableIndicators_.empty()) {
            indicatorView = std::move(storage_->reusableIndicators_.back());
            storage_->reusableIndicators_.pop_back();
            storage_->activeIndicators_[page] = indicatorView;
        } else {
            indicatorView = PageIndicatorView::create();
            storage_->indicatorContentView_->addSubview(indicatorView);
            storage_->activeIndicators_[page] = indicatorView;
        }

        const auto &metrics = pageMetrics[static_cast<size_t>(page)];
        const double itemAlong = storage_->slotAlongLength(metrics, vertical);
        const double runCenter = runOffsets[static_cast<size_t>(page)] + itemAlong * 0.5;
        const double relativeAlong = runCenter - windowRunStart;
        const double centerAlong =
            reversed ? (contentAlong - alongInset - relativeAlong) : (alongInset + relativeAlong);

        indicatorView->setHidden(false);
        indicatorView->setBounds({0.0, 0.0, metrics.slotSize.width, metrics.slotSize.height});
        indicatorView->setCenter(
            vertical ? ipr::Point{contentCross * 0.5, centerAlong}
                     : ipr::Point{centerAlong, contentCross * 0.5}
        );

        const double scale = storage_->indicatorScaleForPage(page);
        indicatorView->setTransform(ipr::Transform3D::scale(scale, scale));

        double activeProgress = (page == storage_->displayedPage_) ? 1.0 : 0.0;
        if (const auto rampIt = storage_->indicatorExpandProgress_.find(page);
            rampIt != storage_->indicatorExpandProgress_.end()) {
            activeProgress = rampIt->second.value;
        }
        indicatorView->configure(
            metrics.passiveImage,
            metrics.passiveSize,
            metrics.activeImage,
            metrics.activeSize,
            inactiveColor,
            activeColor,
            activeProgress,
            traits
        );
    }
}

bool PageControl::advanceAnimations(double timestamp) {
    ensurePrepared();

    double dt = 0.0;
    if (storage_->lastAnimationTimestamp_.has_value()) {
        dt = std::max(0.0, timestamp - *storage_->lastAnimationTimestamp_);
    }
    storage_->lastAnimationTimestamp_ = timestamp;

    static const Spring pageSpring = Spring::fromResponse(pageSpringResponse, 1.0);
    static const Spring scrubSpring = Spring::fromResponse(scrubSpringResponse, 1.0);
    static const Spring platterSpring = Spring::fromResponse(platterSpringResponse, 1.0);

    bool running = false;
    const bool wasPageAnimating = storage_->displayedPagePosition_.animating;
    running = storage_->displayedPagePosition_.advance(pageSpring, dt) || running;
    if (wasPageAnimating && !storage_->displayedPagePosition_.animating &&
        storage_->interactionState_ == PageControlInteractionState::Discrete) {
        storage_->interactionState_ = PageControlInteractionState::None;
    }

    running = storage_->scrubProgress_.advance(scrubSpring, dt) || running;
    running = storage_->contentScale_.advance(scrubSpring, dt) || running;
    if (!storage_->hasGlassBackground_) {
        running = storage_->platterAlpha_.advance(platterSpring, dt) || running;
    }

    for (auto it = storage_->indicatorExpandProgress_.begin();
         it != storage_->indicatorExpandProgress_.end();) {
        const bool activeRamp = it->second.advance(dt);
        running = activeRamp || running;
        if (!activeRamp && it->first != storage_->displayedPage_ && it->second.value <= 0.0) {
            it = storage_->indicatorExpandProgress_.erase(it);
        } else {
            ++it;
        }
    }

    if (storage_->isScrubbing_) {
        int maxFps = 60;
        if (const auto win = window()) {
            if (const auto scene = win->windowScene()) {
                maxFps = std::max(30, scene->maximumFramesPerSecond());
            }
        }
        const double effectiveFps = dt > 1e-4 ? std::clamp(1.0 / dt, 30.0, 240.0) : maxFps;
        storage_->evaluateScrubAtPosition(
            *this, true, effectiveFps, storage_->lastScrubSampleInControl_, [this] { emitValueChanged(); }
        );
        running = true;
    }

    setNeedsLayout();
    layoutIfNeeded();

    if (!running) {
        storage_->lastAnimationTimestamp_.reset();
    }
    return running;
}

std::shared_ptr<View> PageControl::contentViewForTesting() const {
    const_cast<PageControl *>(this)->ensurePrepared();
    return storage_->contentView_;
}

std::shared_ptr<VisualEffectView> PageControl::platterBackgroundViewForTesting() const {
    const_cast<PageControl *>(this)->ensurePrepared();
    return storage_->backgroundView_;
}

std::shared_ptr<View> PageControl::indicatorViewForPageForTesting(int page) const {
    const auto it = storage_->activeIndicators_.find(page);
    return it != storage_->activeIndicators_.end() ? it->second : nullptr;
}

bool PageControl::isPlatterExpandedForTesting() const {
    return storage_->isPlatterExpanded_;
}

double PageControl::continuousStartIndexForTesting() const {
    return storage_->continuousStartIndex_;
}

double PageControl::indicatorScaleForPageForTesting(int page) const {
    return storage_->indicatorScaleForPage(page);
}

} // namespace uiui
