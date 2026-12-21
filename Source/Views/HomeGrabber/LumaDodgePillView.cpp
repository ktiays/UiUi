//
//  Created by ktiays on 2026/11/15.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/HomeGrabber/LumaDodgePillView.h"
#include "Scene/BlurFilter.h"
#include "Scene/ColorBrightnessFilter.h"
#include "Scene/ColorMatrix.h"
#include "Scene/ColorMatrixFilter.h"
#include "Scene/HomeAffordanceBaseFilter.h"
#include "Scene/ImageContent.h"
#include "UiUi/Animation/Spring.h"
#include "UiUi/Events/EventDispatcher.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace uiui {
namespace {

// Procedural 256x1 grayscale ramp mapping backdrop luminance to pill lift intensity.
class LumaDodgePillMapImageSource final : public ipr::ImageSource {
    public:
    ipr::Size pixelSize() const override {
        return {256.0, 1.0};
    }

    bool isOpaque() const override {
        return true;
    }

    bool rasterize(size_t width, size_t height, ipr::Size, std::vector<uint8_t> &pixels) const override {
        if (width == 0 || height == 0) {
            return false;
        }
        pixels.assign(width * height * 4, 0);
        const double denominator = width > 1 ? static_cast<double>(width - 1) : 1.0;
        for (size_t x = 0; x < width; ++x) {
            const double luminance = static_cast<double>(x) / denominator;
            const double t = std::clamp(luminance / 0.78, 0.0, 1.0);
            const double smooth = t * t * (3.0 - 2.0 * t);
            const double response = 0.30 * (1.0 - smooth);
            const auto value = static_cast<uint8_t>(std::lround(response * 255.0));
            for (size_t y = 0; y < height; ++y) {
                uint8_t *texel = pixels.data() + (y * width + x) * 4;
                texel[0] = value;
                texel[1] = value;
                texel[2] = value;
                texel[3] = 255;
            }
        }
        return true;
    }
};

LumaDodgePillStyleSettings interpolateStyleSettings(
    const LumaDodgePillStyleSettings &from, const LumaDodgePillStyleSettings &to, double progress
) {
    LumaDodgePillStyleSettings result;
    result.colorAddOpacity = std::lerp(from.colorAddOpacity, to.colorAddOpacity, progress);
    result.lumaMapPlusColorOpacity =
        std::lerp(from.lumaMapPlusColorOpacity, to.lumaMapPlusColorOpacity, progress);
    result.overlayBlendOpacity = std::lerp(from.overlayBlendOpacity, to.overlayBlendOpacity, progress);
    result.blur = std::lerp(from.blur, to.blur, progress);
    result.brightness = std::lerp(from.brightness, to.brightness, progress);
    result.saturation = std::lerp(from.saturation, to.saturation, progress);
    return result;
}

} // namespace

struct LumaDodgePillView::Filters {
    std::shared_ptr<ipr::HomeAffordanceBaseFilter> homeAffordanceBase =
        std::make_shared<ipr::HomeAffordanceBaseFilter>();
    std::shared_ptr<ipr::BlurFilter> blur = std::make_shared<ipr::BlurFilter>();
    std::shared_ptr<ipr::ColorBrightnessFilter> brightness = std::make_shared<ipr::ColorBrightnessFilter>();
    std::shared_ptr<ipr::ColorMatrixFilter> saturation = std::make_shared<ipr::ColorMatrixFilter>();
};

std::shared_ptr<const ipr::ImageSource> LumaDodgePillView::lumaDodgePillMapImageSource() {
    static const auto source = std::make_shared<const LumaDodgePillMapImageSource>();
    return source;
}

LumaDodgePillView::LumaDodgePillView(LumaDodgePillSettings settings)
    : settings_(std::move(settings)), presentedStyle_(settings_.noneSettings),
      filters_(std::make_unique<Filters>()) {
    initializeBackdrop();
}

LumaDodgePillView::LumaDodgePillView(
    ipr::Rect frame, LumaDodgePillSettings settings, ipr::Size referenceBounds
)
    : settings_(std::move(settings)), referenceBounds_(referenceBounds),
      presentedStyle_(settings_.noneSettings), filters_(std::make_unique<Filters>()) {
    layer()->setBounds({0.0, 0.0, frame.size.width, frame.size.height});
    layer()->setPosition({frame.origin.x + frame.size.width * 0.5, frame.origin.y + frame.size.height * 0.5});
    initializeBackdrop();
}

LumaDodgePillView::~LumaDodgePillView() {
    if (backdropLayer_) {
        backdropLayer_->setLumaChangedHandler(nullptr);
    }
}

// Configures a continuous-corner backdrop layer with scale 1.0, live GPU luma callback, and the four-
// filter homeAffordanceBase + gaussianBlur + colorBrightness + colorSaturate chain.
void LumaDodgePillView::initializeBackdrop() {
    setUserInteractionEnabled(false);
    setShouldAdaptToMaterials(false);
    layer()->setName("LumaDodgePillView");

    backdropLayer_ = std::make_shared<ipr::BackdropLayer>();
    backdropLayer_->setName("LumaDodgePillBackdropLayer");
    backdropLayer_->setScale(1.0);
    backdropLayer_->setClipToBounds(true);
    backdropLayer_->setCornerCurve(ipr::CornerCurve::Continuous);
    backdropLayer_->setLumaChangedHandler([this](double luma) { updateBackgroundLuminance(luma); });

    filters_->homeAffordanceBase->setColorMap(lumaDodgePillMapImageSource());
    filters_->blur->setNormalizesEdges(true);
    filters_->saturation->setPremultipliedValues(false);

    backdropLayer_->setFilters({
        filters_->homeAffordanceBase,
        filters_->blur,
        filters_->brightness,
        filters_->saturation,
    });
    layer()->addSublayer(backdropLayer_);

    applyPresentedStyle();
    updateLumaTracking();
    updateBackdropGeometry();
}

// Enables CABackdropLayer tracksLuma only while an observer is installed and the pill renders an active
// luminance-dodging style (Gray, Black, or White), disabling it for None and Thin and resetting hysteresis
// state when stopped.
void LumaDodgePillView::updateLumaTracking() {
    const bool shouldTrack =
        backgroundLuminanceChangedHandler_ != nullptr &&
        (style_ == LumaDodgePillStyle::Gray || style_ == LumaDodgePillStyle::Black ||
         style_ == LumaDodgePillStyle::White);
    if (backdropLayer_->tracksLuma() != shouldTrack) {
        backdropLayer_->setTracksLuma(shouldTrack);
        if (!shouldTrack) {
            hasLastLuminance_ = false;
            backgroundLuminance_ = LumaDodgePillBackgroundLuminance::Unknown;
        }
    }
}

// -[MTLumaDodgePillView setStyle:].
void LumaDodgePillView::setStyle(LumaDodgePillStyle style) {
    setStyle(style, 0.0, AnimationCurve::Linear);
}

void LumaDodgePillView::setStyle(LumaDodgePillStyle style, double duration, AnimationCurve curve) {
    const auto &targetSettings = settings_.styleSettings(style);
    const double targetOpacity = style == LumaDodgePillStyle::None ? 0.0 : 1.0;
    if (style_ == style && !styleAnimation_ && presentedStyle_ == targetSettings &&
        presentedOpacity_ == targetOpacity) {
        updateLumaTracking();
        return;
    }
    style_ = style;
    updateLumaTracking();
    if (!(duration > 0.0) || !std::isfinite(duration)) {
        styleAnimation_.reset();
        presentedStyle_ = targetSettings;
        presentedOpacity_ = targetOpacity;
        applyPresentedStyle();
        return;
    }

    StyleAnimation animation;
    animation.fromStyle = presentedStyle_;
    animation.toStyle = targetSettings;
    animation.fromOpacity = presentedOpacity_;
    animation.toOpacity = targetOpacity;
    animation.duration = duration;
    animation.curve = curve;
    animation.startTimestamp = currentDispatcherTimestamp();
    styleAnimation_ = animation;

    backdropLayer_->setEnabled(true);
    backdropLayer_->setOpacity(1.0);
    setNeedsAnimationUpdate();
}

void LumaDodgePillView::setBackgroundLuminanceBias(LumaDodgePillBackgroundLuminance bias) {
    backgroundLuminanceBias_ = bias;
}

void LumaDodgePillView::setBackgroundLuminanceChangedHandler(
    std::function<void(LumaDodgePillView &)> handler
) {
    backgroundLuminanceChangedHandler_ = std::move(handler);
    updateLumaTracking();
}

void LumaDodgePillView::setSettings(const LumaDodgePillSettings &settings) {
    if (settings_ == settings) {
        return;
    }
    settings_ = settings;
    if (styleAnimation_) {
        styleAnimation_->toStyle = settings_.styleSettings(style_);
    } else {
        presentedStyle_ = settings_.styleSettings(style_);
    }
    applyPresentedStyle();
    setNeedsLayout();
}

void LumaDodgePillView::setReferenceBounds(ipr::Size referenceBounds) {
    if (referenceBounds_ == referenceBounds) {
        return;
    }
    referenceBounds_ = referenceBounds;
    setNeedsLayout();
}

// -[MTLumaDodgePillView resetBackgroundLuminanceHysteresis].
void LumaDodgePillView::resetBackgroundLuminanceHysteresis() {
    backgroundLuminance_ = LumaDodgePillBackgroundLuminance::Unknown;
    if (hasLastLuminance_) {
        updateBackgroundLuminance(lastLuminance_);
    }
}

// -[MTLumaDodgePillView backdropLayer:didChangeLuma:].
void LumaDodgePillView::updateBackgroundLuminance(double luminance) {
    if (!std::isfinite(luminance) || luminance < 0.0) {
        return;
    }
    const double clamped = std::clamp(luminance, 0.0, 1.0);
    lastLuminance_ = clamped;
    hasLastLuminance_ = true;

    LumaDodgePillBackgroundLuminance next = backgroundLuminance_;
    if (clamped >= settings_.brightLumaThreshold) {
        next = LumaDodgePillBackgroundLuminance::Light;
    } else if (clamped <= settings_.darkLumaThreshold) {
        next = LumaDodgePillBackgroundLuminance::Dark;
    } else if (backgroundLuminance_ == LumaDodgePillBackgroundLuminance::Unknown) {
        if (backgroundLuminanceBias_ != LumaDodgePillBackgroundLuminance::Unknown) {
            next = backgroundLuminanceBias_;
        } else if (style_ == LumaDodgePillStyle::White) {
            next = LumaDodgePillBackgroundLuminance::Dark;
        } else if (style_ == LumaDodgePillStyle::Black) {
            next = LumaDodgePillBackgroundLuminance::Light;
        } else {
            next = clamped >= settings_.initialLumaThreshold ? LumaDodgePillBackgroundLuminance::Light
                                                             : LumaDodgePillBackgroundLuminance::Dark;
        }
    }

    if (next != backgroundLuminance_) {
        backgroundLuminance_ = next;
        if (backgroundLuminanceChangedHandler_) {
            backgroundLuminanceChangedHandler_(*this);
        }
    }
}

// +[MTLumaDodgePillView suggestedSizeForContentWidth:withSettings:] and -[MTLumaDodgePillView
// suggestedSizeForContentWidth:].
ipr::Size LumaDodgePillView::suggestedSizeForContentWidth(double contentWidth) const {
    const double longSide = std::max(referenceBounds_.width, referenceBounds_.height);
    const double shortSide = std::min(referenceBounds_.width, referenceBounds_.height);
    double width = settings_.minWidth;
    if (longSide > shortSide && contentWidth > 0.0) {
        const double fraction = std::clamp((contentWidth - shortSide) / (longSide - shortSide), 0.0, 1.0);
        width = settings_.minWidth + fraction * (settings_.maxWidth - settings_.minWidth);
    }
    return {width, settings_.height};
}

// -[MTLumaDodgePillView sizeThatFits:].
ipr::Size LumaDodgePillView::sizeThatFits(ipr::Size availableSize) const {
    return suggestedSizeForContentWidth(availableSize.width);
}

// -[MTLumaDodgePillView bounce].
void LumaDodgePillView::bounce() {
    bounceStartTimestamp_ = currentDispatcherTimestamp();
    if (!bounceStartTimestamp_) {
        // Armed sentinel: advanceAnimations captures the first frame timestamp when no dispatcher clock
        // is active yet.
        bounceStartTimestamp_ = -1.0;
    }
    setNeedsAnimationUpdate();
}

void LumaDodgePillView::layoutSubviews() {
    View::layoutSubviews();
    updateBackdropGeometry();
}

bool LumaDodgePillView::advanceAnimations(double timestamp) {
    if (!std::isfinite(timestamp)) {
        return styleAnimation_.has_value() || bounceStartTimestamp_.has_value();
    }

    bool running = false;

    if (styleAnimation_) {
        auto &animation = *styleAnimation_;
        if (!animation.startTimestamp || timestamp < *animation.startTimestamp) {
            animation.startTimestamp = timestamp;
        }
        const double elapsed = std::max(0.0, timestamp - *animation.startTimestamp);
        const double linear = (animation.duration > 0.0 && elapsed + 1e-6 < animation.duration)
                                  ? std::clamp(elapsed / animation.duration, 0.0, 1.0)
                                  : 1.0;
        const double curved = ViewAnimation::progress(animation.curve, linear);
        if (linear < 1.0) {
            presentedStyle_ = interpolateStyleSettings(animation.fromStyle, animation.toStyle, curved);
            presentedOpacity_ = 1.0;
            running = true;
        } else {
            presentedStyle_ = animation.toStyle;
            presentedOpacity_ = animation.toOpacity;
            styleAnimation_.reset();
        }
        applyPresentedStyle();
    }

    if (bounceStartTimestamp_) {
        if (*bounceStartTimestamp_ < 0.0 || timestamp < *bounceStartTimestamp_) {
            bounceStartTimestamp_ = timestamp;
        }
        const double elapsed = std::max(0.0, timestamp - *bounceStartTimestamp_);
        static const Spring bounceSpring = Spring::fromPhysical(1.0, 300.0, 13.0);
        const double displacement = settings_.bounceDisplacement;
        const double reboundDelay = std::max(0.0, settings_.bounceReboundDelay);
        const double firstImpulse = bounceSpring.value(-displacement, elapsed);
        const double secondImpulse =
            elapsed > reboundDelay ? bounceSpring.value(displacement, elapsed - reboundDelay) : 0.0;
        bounceOffsetY_ = firstImpulse + secondImpulse;

        const double settleDuration = reboundDelay + bounceSpring.settlingDuration(displacement, 1e-4);
        if (elapsed >= settleDuration && std::abs(bounceOffsetY_) <= 1e-4) {
            bounceOffsetY_ = 0.0;
            bounceStartTimestamp_.reset();
        } else {
            running = true;
        }
        updateBackdropGeometry();
    }

    return running;
}

// -[MTLumaDodgePillView _updateStyle].
void LumaDodgePillView::applyPresentedStyle() {
    filters_->homeAffordanceBase->setAddWhite(settings_.colorAddWhiteness * presentedStyle_.colorAddOpacity);
    filters_->homeAffordanceBase->setAmount(presentedStyle_.lumaMapPlusColorOpacity);
    filters_->homeAffordanceBase->setOverlayOpacity(presentedStyle_.overlayBlendOpacity);
    filters_->blur->setRadius(presentedStyle_.blur);
    filters_->brightness->setAmount(presentedStyle_.brightness);
    filters_->saturation->setColorMatrix(
        ipr::ColorMatrix::saturation(static_cast<float>(presentedStyle_.saturation))
    );

    const bool active = styleAnimation_.has_value() || style_ != LumaDodgePillStyle::None;
    backdropLayer_->setEnabled(active);
    backdropLayer_->setOpacity(active ? 1.0 : 0.0);
}

void LumaDodgePillView::updateBackdropGeometry() {
    const auto size = bounds().size;
    backdropLayer_->setBounds({0.0, 0.0, size.width, size.height});
    backdropLayer_->setPosition({size.width * 0.5, size.height * 0.5 + bounceOffsetY_});
    backdropLayer_->setCornerRadius(size.height * 0.5);
}

std::optional<double> LumaDodgePillView::currentDispatcherTimestamp() const {
    if (const auto dispatcher = EventDispatcher::eventDispatcherForView(*this)) {
        if (dispatcher->currentTime() > 0.0) {
            return dispatcher->currentTime();
        }
    }
    return std::nullopt;
}

} // namespace uiui
