//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//
#include "UiUi/Interactions/FlexInteraction/FlexInteraction.h"
#include "Source/Interactions/FlexInteraction/FlexPanGestureRecognizer.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Animation/Spring.h"
#include "Scene/ImageContent.h"
#include "Scene/VibrantColorMatrixFilter.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace uiui {
namespace {
struct Spec {
    double lift = 16, threshold = 6000, normalization = 10000, movement = 10;
    double minimum = 0.9, maximum = 1.1;
    double response = 0.4, damping = 0.375, trackingResponse = 0.262, trackingDamping = 0.625;
    double bigGlow = 1, littleGlow = 0.3, dissipation = 50;
    // The scale spring's retargetImpulse and trackingRetargetImpulse (equal in every variant spec).
    double retargetImpulse = 0;
};

Spec specification(ipr::Size size, FlexVariant variant) {
    Spec s;
    if (variant == FlexVariant::Loupe || variant == FlexVariant::LiquidLens ||
        variant == FlexVariant::SmallLoupe) {
        const double t = variant == FlexVariant::Loupe ? 1
                         : variant == FlexVariant::SmallLoupe
                             ? 0
                             : std::clamp((std::min(size.width, size.height) - 37) / 33, 0.0, 1.0);
        s.lift = 0;
        s.threshold = variant == FlexVariant::SmallLoupe ? 6000 : 0;
        s.normalization = std::lerp(2000, 2500, t);
        s.movement = std::lerp(10, 100, t);
        s.minimum = std::lerp(0.9, 0.75, t);
        s.maximum = std::lerp(1.1, 1.15, t);
        s.response = s.trackingResponse = std::lerp(0.444, 0.5, t);
        s.damping = std::lerp(0.56, 1, t);
        s.trackingDamping = std::lerp(0.56, 0.9, t);
        s.bigGlow = s.littleGlow = 0;
        s.retargetImpulse = variant == FlexVariant::SmallLoupe ? 0.032 : 0;
        return s;
    }
    if (variant == FlexVariant::Menu) {
        s.lift = 0;
        s.movement = 5;
        s.response = 0.6;
        s.damping = s.trackingDamping = 0.5;
        s.trackingResponse = 0.15;
        s.retargetImpulse = 0.016;
        s.bigGlow = 0;
        s.littleGlow = 0.5;
        return s;
    }
    if (variant == FlexVariant::UltraSmall ||
        (variant == FlexVariant::Automatic && std::max(size.width, size.height) < 120)) {
        s.threshold = 2000;
        s.littleGlow = 1;
        return s;
    }
    const double t = variant == FlexVariant::Large ? 1
                     : variant == FlexVariant::Small
                         ? 0
                         : std::clamp((std::min(size.width, size.height) - 44) / 116, 0.0, 1.0);
    const double springT = variant == FlexVariant::Large ? 1
                           : variant == FlexVariant::Small
                               ? 0
                               : std::clamp((std::max(size.width, size.height) - 44) / 116, 0.0, 1.0);
    s.lift = std::lerp(16, 4, t);
    s.threshold = std::lerp(6000, 24000, t);
    s.movement = std::lerp(10, 5, t);
    s.response = std::lerp(0.4, 0.36, springT);
    s.damping = std::lerp(0.375, 0.6, springT);
    s.trackingResponse = std::lerp(0.262, 0.314, springT);
    s.bigGlow = std::lerp(1, 0, t);
    s.littleGlow = std::lerp(0.3, 0.2, t);
    return s;
}

double softLimit(double value, double lower, double upper) {
    if (upper <= lower) {
        return lower;
    }
    const double tail = (upper - lower) / 3;
    if (value < lower) {
        return lower + tail * std::tanh(.55 * (value - lower) / tail);
    }
    if (value > upper) {
        return upper + tail * std::tanh(.55 * (value - upper) / tail);
    }
    return value;
}

bool finite(ipr::Point point) {
    return std::isfinite(point.x) && std::isfinite(point.y);
}

class GlowCoverage final : public ipr::ImageSource {
    public:
    static constexpr size_t side = 96;
    // The image's extent in multiples of D; the coverage at its edge is about 1%.
    static constexpr double extent = 3;

    GlowCoverage() : pixels_(side * side * 4) {
        // Radial coverage of a disk of radius 1/2 blurred with deviation 1/2, in units of D.
        constexpr size_t tableSize = 256;
        constexpr int samples = 48;
        const double maximum = extent * 0.5 * std::sqrt(2.0);
        std::array<double, tableSize> table{};
        for (size_t index = 0; index < tableSize; ++index) {
            const double distance = maximum * index / (tableSize - 1);
            double sum = 0;
            for (int i = 0; i < samples; ++i) {
                const double x = -0.5 + (i + 0.5) / samples;
                for (int j = 0; j < samples; ++j) {
                    const double y = -0.5 + (j + 0.5) / samples;
                    if (x * x + y * y <= 0.25) {
                        sum += std::exp(-((x - distance) * (x - distance) + y * y) * 2);
                    }
                }
            }
            // The Gaussian's normalization, 1 / (2 pi sigma^2), with sigma 1/2.
            table[index] = sum / (samples * samples) * 2 / std::numbers::pi;
        }
        for (size_t y = 0; y < side; ++y) {
            for (size_t x = 0; x < side; ++x) {
                const double u = ((x + 0.5) / side - 0.5) * extent;
                const double v = ((y + 0.5) / side - 0.5) * extent;
                const double position = std::hypot(u, v) / maximum * (tableSize - 1);
                const size_t lower = std::min(tableSize - 2, static_cast<size_t>(position));
                const double fraction = std::clamp(position - lower, 0.0, 1.0);
                const double coverage = std::lerp(table[lower], table[lower + 1], fraction);
                const auto value = static_cast<uint8_t>(std::lround(std::clamp(coverage, 0.0, 1.0) * 255));
                std::fill_n(&pixels_[(y * side + x) * 4], 4, value);
            }
        }
    }

    ipr::Size pixelSize() const override {
        return {double(side), double(side)};
    }

    bool rasterize(
        size_t width, size_t height, ipr::Size contentSize, std::vector<uint8_t> &pixels
    ) const override {
        if (contentSize != pixelSize() || width < side || height < side || width > SIZE_MAX / 4 ||
            height > SIZE_MAX / (width * 4)) {
            return false;
        }
        pixels.assign(width * height * 4, 0);
        for (size_t y = 0; y < side; ++y) {
            std::copy_n(&pixels_[y * side * 4], side * 4, &pixels[y * width * 4]);
        }
        return true;
    }

    static const std::shared_ptr<const GlowCoverage> &shared() {
        static const auto coverage = std::make_shared<const GlowCoverage>();
        return coverage;
    }

    private:
    std::vector<uint8_t> pixels_;
};

// The composited child supplies the coverage in the vibrant layer's coordinates.
class GlowView final : public View {
    public:
    explicit GlowView(bool localized, const FlexGlowConfiguration &configuration = {}, bool dark = false)
        : localized_(localized) {
        backdrop_ = std::make_shared<ipr::Layer>();
        matrix_ = std::make_shared<ipr::VibrantColorMatrixFilter>();
        matrix_->setBackdropAware(true);
        ipr::ColorMatrix color;
        if (localized) {
            double white = dark ? 0.75 : 0.4;
            if (configuration.tintLuminance) {
                white = std::lerp(0.7, 0.25, std::pow(*configuration.tintLuminance, 1.25));
            } else if (configuration.clearGlass) {
                white = 0.7;
            } else if (configuration.backdropLuminance) {
                white = std::lerp(0.9, 0.25, std::pow(*configuration.backdropLuminance, 1.25));
            }
            const float gain = static_cast<float>(1.0 / (1.0 - std::min(white, 255.0 / 256.0)));
            color = ipr::ColorMatrix::saturation(1.5f);
            color.m11 *= gain;
            color.m12 *= gain;
            color.m13 *= gain;
            color.m21 *= gain;
            color.m22 *= gain;
            color.m23 *= gain;
            color.m31 *= gain;
            color.m32 *= gain;
            color.m33 *= gain;
            if (configuration.clearGlass && !configuration.tintLuminance && configuration.addsLuminance) {
                color.m15 = color.m25 = color.m35 = 0.5f;
            }
        } else {
            color = ipr::ColorMatrix::saturation(1.2f);
            color.m15 = color.m25 = color.m35 = 0.05f;
        }
        matrix_->setColorMatrix(color);
        // Clamp mapped color channels to standard range [0, 1] before mixing with the backdrop so
        // high-gain highlights do not over-brighten on neutral backdrops.
        matrix_->setClampLimit(1);
        if (localized) {
            mask_ = std::make_shared<ipr::Layer>();
            mask_->setContent(std::make_shared<ipr::ImageContent>(GlowCoverage::shared()));
            // The coverage is the vibrant layer's sublayer and composites normally; only its alpha
            // counts.
            backdrop_->addSublayer(mask_);
        } else {
            // The full glow's coverage, as UIKit's glow is a UIView with a white background.
            backdrop_->setBackgroundColor({1, 1, 1, 1});
        }
        backdrop_->setFilters({matrix_});
        layer()->addSublayer(backdrop_);
        setUserInteractionEnabled(false);
    }

    protected:
    void layoutSubviews() override {
        const auto rect = bounds();
        if (localized_) {
            const double margin = rect.size.width * (GlowCoverage::extent - 1) / 2;
            const ipr::Rect capture{
                -margin, -margin, rect.size.width + 2 * margin, rect.size.height + 2 * margin
            };
            backdrop_->setFrame(capture);
            mask_->setFrame({0, 0, capture.size.width, capture.size.height});
        } else {
            backdrop_->setFrame(rect);
        }
    }

    private:
    bool localized_;
    std::shared_ptr<ipr::Layer> backdrop_;
    std::shared_ptr<ipr::VibrantColorMatrixFilter> matrix_;
    std::shared_ptr<ipr::Layer> mask_;
};

class GlowContainer final : public View {
    public:
    GlowContainer() {
        layer()->setAllowsGroupBlending(false);
    }

    protected:
    void updatePrivateSubviewClipping(const std::shared_ptr<ipr::Layer> &source) override {
        layer()->setPropertyMatch(source, ipr::LayerProperty::CornerRadii | ipr::LayerProperty::CornerCurve);
        setClipsToBounds(true);
    }
};
} // namespace

VelocityIntegrator::Configuration FlexInteraction::movementIntegratorConfiguration() {
    return {5, 0.05, 0.3, 0.3, 0.3, true, false};
}

FlexUpdate FlexInteraction::target(
    ipr::Size size,
    FlexVariant variant,
    FlexSources sources,
    ipr::Point translation,
    ipr::Point internal,
    VelocityIntegrator::Sample movement,
    bool active,
    bool liftEnabled,
    bool flexEnabled,
    double pulseVelocity,
    double anchorY
) {
    FlexUpdate result;
    result.active = active;
    if (!active || size.width <= 0 || size.height <= 0 || !std::isfinite(size.width) ||
        !std::isfinite(size.height) || !finite(translation) || !finite(internal) ||
        !finite(movement.velocity) || !finite(movement.acceleration) || !std::isfinite(pulseVelocity) ||
        !std::isfinite(anchorY)) {
        return result;
    }
    const auto s = specification(size, variant);
    if ((static_cast<unsigned>(sources) & 1) != 0) {
        const double lift = liftEnabled ? 1 + s.lift / std::max(size.width, size.height) : 1;
        result.scale = {lift, lift};
        if (flexEnabled && s.threshold > 0) {
            const auto amount = [&](double total, double inside, double dimension) {
                const double weight = variant == FlexVariant::Menu ? 40 / dimension : 0.25;
                return (std::abs(total) - std::abs(inside) + std::abs(inside) * weight) / s.threshold;
            };
            const double x = amount(translation.x, internal.x, size.width);
            const double y = amount(translation.y, internal.y, size.height);
            result.scale.x += x - y;
            result.scale.y += y - x;
            result.translation = {
                size.width * std::copysign(x, translation.x), size.height * std::copysign(y, translation.y)
            };
        }
    }
    if (flexEnabled && variant == FlexVariant::Menu) {
        const double direction = 1 - 2 * anchorY;
        const double pulse = pulseVelocity * direction / 8000;
        const double sx = 1 - pulse * 50 / size.width;
        const double sy = 1 + pulse * 32 / size.height;
        result.scale.x = softLimit(result.scale.x * sx, 0.9, 1.1);
        result.scale.y = softLimit(result.scale.y * sy, 0.9, 1.1);
        result.translation.y -= direction * size.height * (1 - sy) * 0.7;
    } else if (flexEnabled && (static_cast<unsigned>(sources) & 2) != 0) {
        const double lx = std::max(s.minimum, 1 - s.movement / size.width);
        const double ux = std::min(s.maximum, 1 + s.movement / size.width);
        const double ly = std::max(s.minimum, 1 - s.movement / size.height);
        const double uy = std::min(s.maximum, 1 + s.movement / size.height);
        const double ax = movement.acceleration.x / s.normalization;
        const double ay = movement.acceleration.y / s.normalization;
        const auto limit = softLimit;
        const double xx = limit(1 + ax * (ux - 1), lx, ux);
        const double xy = limit(1 + ax * (ly - 1), ly, uy);
        const double yy = limit(1 + ay * (uy - 1), ly, uy);
        const double yx = limit(1 + ay * (lx - 1), lx, ux);
        result.scale.x += xx + yx - 2;
        result.scale.y += xy + yy - 2;
        result.translation.x += (1 - xx) * size.width * 0.5 * std::copysign(1.0, movement.velocity.x);
        result.translation.y += (1 - yy) * size.height * 0.5 * std::copysign(1.0, movement.velocity.y);
    }
    return result;
}

Spring FlexInteraction::springForVariant(ipr::Size size, FlexVariant variant, bool tracking) {
    const auto s = specification(size, variant);
    return Spring::fromResponse(
        tracking ? s.trackingResponse : s.response, tracking ? s.trackingDamping : s.damping
    );
}

FlexInteraction::FlexInteraction() = default;

FlexInteraction::~FlexInteraction() {
    cleanup();
}

void FlexInteraction::setDelegate(const std::shared_ptr<FlexInteractionDelegate> &delegate) {
    delegate_ = delegate;
}

FlexActivationMode FlexInteraction::resolvedActivationMode() const {
    return activationMode_ == FlexActivationMode::Automatic ? FlexActivationMode::OnContact : activationMode_;
}

void FlexInteraction::setPreferredActivationMode(FlexActivationMode mode) {
    if (activationMode_ == mode) {
        return;
    }
    activationMode_ = mode;
    deactivate();
    if (resolvedActivationMode() == FlexActivationMode::Always && view()) {
        activateIfPermitted();
    }
}

void FlexInteraction::setPreferredVariant(FlexVariant variant) {
    variant_ = variant;
    setNeedsAnimationUpdate();
}

void FlexInteraction::setPreferredFlexSources(FlexSources sources) {
    sources_ = sources;
    setNeedsAnimationUpdate();
}

void FlexInteraction::setTranslation(ipr::Point translation) {
    if (!finite(translation)) {
        throw std::invalid_argument("Translation must be finite");
    }
    translation_ = translation;
    setNeedsAnimationUpdate();
}

void FlexInteraction::setInternalTranslation(ipr::Point translation) {
    if (!finite(translation)) {
        throw std::invalid_argument("Translation must be finite");
    }
    internalTranslation_ = translation;
    setNeedsAnimationUpdate();
}

void FlexInteraction::setLiftEnabled(bool enabled) {
    liftEnabled_ = enabled;
    setNeedsAnimationUpdate();
}

void FlexInteraction::setFlexEnabled(bool enabled) {
    flexEnabled_ = enabled;
    setNeedsAnimationUpdate();
}

void FlexInteraction::setGlowEnabled(bool enabled) {
    glowEnabled_ = enabled;
    if (!enabled) {
        removeGlow();
    }
}

void FlexInteraction::setGlowConfiguration(FlexGlowConfiguration configuration) {
    const auto valid = [](std::optional<double> value) {
        return !value || (std::isfinite(*value) && *value >= 0 && *value <= 1);
    };
    if (!valid(configuration.tintLuminance) || !valid(configuration.backdropLuminance)) {
        throw std::invalid_argument("Glow luminance must be finite and in [0, 1]");
    }
    glowConfiguration_ = configuration;
    if (glowTarget_ > 0) {
        showGlow(glowLocation_);
    }
}

FlexUpdate FlexInteraction::currentUpdate() const {
    auto update = animation_.output();
    update.active = active_;
    return update;
}

void FlexInteraction::activateIfPermitted() {
    if (active_ || !view()) {
        return;
    }
    active_ = true;
    integrator_.reset();
    movementSampleTime_.reset();
    lastMovement_ = {};
    setNeedsAnimationUpdate();
    if (const auto receiver = delegate()) {
        receiver->didIssueUpdate(*this, currentUpdate());
    }
}

void FlexInteraction::deactivate() {
    releaseAfterSample_ = false;
    active_ = false;
    contact_ = false;
    translation_ = internalTranslation_ = {};
    integrator_.reset();
    movementSampleTime_.reset();
    lastMovement_ = {};
    glowTarget_ = 0;
    setNeedsAnimationUpdate();
}

void FlexInteraction::willMoveToView(const std::shared_ptr<View> &) {
    cleanup();
}

void FlexInteraction::didMoveToView(const std::shared_ptr<View> &host) {
    if (!host) {
        return;
    }
    attachToWindow(host->window());
    if (resolvedActivationMode() == FlexActivationMode::Always) {
        activateIfPermitted();
    }
}

void FlexInteraction::didMoveToWindow(
    const std::shared_ptr<Window> &, const std::shared_ptr<Window> &window
) {
    cleanup();
    attachToWindow(window);
    if (window && resolvedActivationMode() == FlexActivationMode::Always) {
        activateIfPermitted();
    }
}

void FlexInteraction::attachToWindow(const std::shared_ptr<Window> &window) {
    if (!window) {
        return;
    }
    if (!panGesture_) {
        panGesture_ = std::make_shared<detail::FlexPanGestureRecognizer>();
        const auto weak = std::weak_ptr(std::static_pointer_cast<FlexInteraction>(shared_from_this()));
        const auto recognizer = std::weak_ptr(panGesture_);
        panGesture_->setShouldBegin([weak, recognizer] {
            const auto self = weak.lock();
            const auto pan = recognizer.lock();
            return self && pan && self->gestureRecognizerShouldBegin(*pan);
        });
        panGesture_->addTarget(
            std::static_pointer_cast<FlexInteraction>(shared_from_this()), &FlexInteraction::handlePan
        );
    }
    panGestureWindow_ = window;
    window->addGestureRecognizer(panGesture_);
}

void FlexInteraction::cleanup() {
    if (panGesture_) {
        if (const auto window = panGestureWindow_.lock()) {
            window->removeGestureRecognizer(panGesture_);
        }
        panGestureWindow_.reset();
    }
    // Destruction after the view has expired has no transform to restore.
    if (view()) {
        setTransformContribution(std::nullopt);
    }
    removeGlow();
    active_ = contact_ = false;
    contactSampled_ = releaseAfterSample_ = false;
    animation_.reset();
    translation_ = internalTranslation_ = {};
    timestamp_.reset();
    pulsePosition_ = pulseVelocity_ = 0;
    integrator_.reset();
    movementSampleTime_.reset();
    lastMovement_ = {};
}

bool FlexInteraction::gestureRecognizerShouldBegin(const GestureRecognizer &recognizer) {
    const auto host = view();
    const auto window = host ? host->window() : nullptr;
    if (!window) {
        return false;
    }
    if (const auto receiver = delegate()) {
        const auto local = recognizer.locationInView(host);
        return local && receiver->shouldBeginAtPoint(*this, *local);
    }
    const auto point = recognizer.locationInView(window);
    const auto hit = point ? window->hitTest(*point) : nullptr;
    return hit && hit->isDescendantOfView(host);
}

void FlexInteraction::handlePan(const detail::FlexPanGestureRecognizer &recognizer) {
    const auto host = view();
    const auto window = host ? host->window() : nullptr;
    const auto point = window ? recognizer.locationInView(window) : std::nullopt;
    const auto translation = window ? recognizer.translationInView(window) : std::nullopt;
    if (!point || !translation) {
        receiveContact(static_cast<int>(GestureState::Cancelled), {}, {});
        return;
    }
    receiveContact(
        static_cast<int>(recognizer.state()), *point, {point->x - translation->x, point->y - translation->y}
    );
}

void FlexInteraction::receiveContact(int phase, ipr::Point point, ipr::Point initial) {
    const auto host = view();
    const auto window = host ? host->window() : nullptr;
    if (!window) {
        return;
    }
    const auto local = window->convertPointToView(point, host);
    const auto origin = window->convertPointToView(initial, host);
    if (!local || !origin) {
        deactivate();
        return;
    }
    const auto bounds = host->bounds();
    const ipr::Point clipped{
        std::clamp(local->x - bounds.origin.x, 0.0, std::max(0.0, bounds.size.width)),
        std::clamp(local->y - bounds.origin.y, 0.0, std::max(0.0, bounds.size.height))
    };
    if (phase == static_cast<int>(GestureState::Began)) {
        contactCancelled_ = false;
    } else if (contactCancelled_) {
        if (phase != static_cast<int>(GestureState::Changed)) {
            contactCancelled_ = false;
        }
        return;
    }
    if (phase == static_cast<int>(GestureState::Began)) {
        // A beginning pan sets translationY to 0 at rest without animation.
        pulsePosition_ = pulseVelocity_ = 0;
        contact_ = true;
        contactSampled_ = releaseAfterSample_ = false;
        if (resolvedActivationMode() == FlexActivationMode::OnContact) {
            activateIfPermitted();
            initialTouch_ = {local->x - bounds.origin.x, local->y - bounds.origin.y};
            showGlow(clipped);
        }
    } else if (phase == static_cast<int>(GestureState::Changed)) {
        if (resolvedActivationMode() == FlexActivationMode::OnContact) {
            translation_ = {local->x - origin->x, local->y - origin->y};
            internalTranslation_ = {clipped.x - initialTouch_.x, clipped.y - initialTouch_.y};
            dissipated_ = dissipated_ || std::hypot(
                                             local->x - bounds.origin.x - initialTouch_.x,
                                             local->y - bounds.origin.y - initialTouch_.y
                                         ) > 50;
            glowLocation_ = clipped;
        }
    } else {
        contact_ = false;
        translation_ = internalTranslation_ = {};
        if (resolvedActivationMode() == FlexActivationMode::OnContact) {
            // Preserve a press that begins and ends between two host display updates.
            // Sample its explicit springs once before retargeting them to rest.
            releaseAfterSample_ =
                active_ && !contactSampled_ && phase == static_cast<int>(GestureState::Ended);
            if (!releaseAfterSample_) {
                deactivate();
            }
        }
        if (!releaseAfterSample_) {
            glowTarget_ = 0;
        }
    }
    setNeedsAnimationUpdate();
}

void FlexInteraction::cancelContact() {
    if (!contact_) {
        return;
    }
    contactCancelled_ = true;
    contact_ = false;
    releaseAfterSample_ = false;
    translation_ = internalTranslation_ = {};
    if (resolvedActivationMode() == FlexActivationMode::OnContact) {
        deactivate();
    }
    glowTarget_ = 0;
    setNeedsAnimationUpdate();
}

void FlexInteraction::showGlow(ipr::Point location) {
    const auto host = view();
    if (!glowEnabled_ || !host) {
        return;
    }
    if (!glow_) {
        glow_ = std::make_shared<GlowContainer>();
        glow_->setUserInteractionEnabled(false);
        bigGlow_ = std::make_shared<GlowView>(false);
        bigGlow_->setUserInteractionEnabled(false);
        glow_->addSubview(bigGlow_);
        glow_->setAlpha(1);
        bigGlow_->setAlpha(0);
        host->addPrivateSubview(glow_);
    }
    if (littleGlow_) {
        glowTails_.push_back(
            {littleGlow_, littleGlow_->alpha(), littleVelocity_, glowScale_, glowScaleVelocity_}
        );
    }
    littleGlow_ = std::make_shared<GlowView>(
        true, glowConfiguration_, host->traitCollection().userInterfaceStyle == UserInterfaceStyle::Dark
    );
    littleGlow_->setAlpha(0);
    glow_->addSubview(littleGlow_);
    littleOpacity_ = littleVelocity_ = 0;
    const auto size = host->bounds().size;
    bigGlow_->setFrame({0, 0, size.width, size.height});
    const double diameter = std::min(160.0, 1.5 * std::min(size.width, size.height));
    littleGlow_->setBounds({0, 0, diameter, diameter});
    littleGlow_->setCenter(location);
    glowScale_ = 1;
    glowScaleVelocity_ = 0;
    dissipated_ = false;
    glowLocation_ = location;
    glowLocationVelocity_ = {};
    glowTarget_ = 1;
    setNeedsAnimationUpdate();
}

void FlexInteraction::updateGlow(double dt) {
    if (!glow_) {
        return;
    }
    const auto host = view();
    if (!host) {
        removeGlow();
        return;
    }
    for (auto &tail : glowTails_) {
        const auto spring = Spring::fromResponse(0.5, 1);
        spring.update(tail.opacity, tail.opacityVelocity, 0, dt);
        spring.update(tail.scale, tail.scaleVelocity, 4, dt);
        tail.view->setAlpha(tail.opacity);
        tail.view->setTransform(ipr::Transform3D::scale(tail.scale, tail.scale));
    }
    std::erase_if(glowTails_, [](const auto &tail) {
        if (tail.opacity > 0.001) {
            return false;
        }
        tail.view->removeFromSuperview();
        return true;
    });
    const auto s = specification(host->bounds().size, variant_);
    const auto opacitySpring = Spring::fromResponse(glowTarget_ > 0 ? 0.1 : 0.5, 1);
    opacitySpring.update(glowOpacity_, glowVelocity_, glowTarget_, dt);
    Spring::fromResponse(dissipated_ || glowTarget_ == 0 ? 0.5 : 0.1, 1)
        .update(littleOpacity_, littleVelocity_, glowTarget_ * (dissipated_ ? 0.5 : 1), dt);
    auto location = littleGlow_->center();
    const auto trackingSpring = Spring::fromResponse(0.15, 1);
    trackingSpring.update(location.x, glowLocationVelocity_.x, glowLocation_.x, dt);
    trackingSpring.update(location.y, glowLocationVelocity_.y, glowLocation_.y, dt);
    littleGlow_->setCenter(location);
    bigGlow_->setFrame({0, 0, host->bounds().size.width, host->bounds().size.height});
    bigGlow_->setAlpha(s.bigGlow * glowOpacity_);
    littleGlow_->setAlpha(s.littleGlow * littleOpacity_);
    Spring::fromResponse(dissipated_ || glowTarget_ == 0 ? 0.5 : 0.1, 1)
        .update(glowScale_, glowScaleVelocity_, glowTarget_ == 0 ? 4 : (dissipated_ ? 2 : 1), dt);
    littleGlow_->setTransform(ipr::Transform3D::scale(glowScale_, glowScale_));
    if (glowTarget_ == 0 && glowOpacity_ < 0.001 && glowTails_.empty()) {
        removeGlow();
    }
}

void FlexInteraction::removeGlow() {
    glowTails_.clear();
    if (glow_) {
        glow_->layer()->removePropertyMatches();
        glow_->removeFromSuperview();
        glow_.reset();
        bigGlow_.reset();
        littleGlow_.reset();
    }
    glowOpacity_ = littleOpacity_ = glowTarget_ = 0;
    glowVelocity_ = littleVelocity_ = 0;
}

void FlexInteraction::applyUpdate() {
    ipr::Transform3D transform;
    const auto update = animation_.output();
    transform.m11 = update.scale.x;
    transform.m22 = update.scale.y;
    transform.m41 = update.translation.x * update.scale.x;
    transform.m42 = update.translation.y * update.scale.y;
    setTransformContribution(transform == ipr::Transform3D{} ? std::nullopt : std::optional(transform));
    if (const auto receiver = delegate()) {
        receiver->didIssueUpdate(*this, currentUpdate());
    }
}

bool FlexInteraction::advanceAnimations(double timestamp) {
    const auto host = view();
    if (!host) {
        return false;
    }
    if (!std::isfinite(timestamp) || (timestamp_ && timestamp <= *timestamp_)) {
        return true;
    }
    const double dt = timestamp_ ? timestamp - *timestamp_ : 0;
    timestamp_ = timestamp;
    VelocityIntegrator::Sample movement{};
    if (active_) {
        const auto window = host->window();
        const auto rect = host->bounds();
        // The update link's handler samples the bounds centre converted into the window through
        // presentation layers, which apply the flex's own modifier: the drawn centre, drift included. UiUi
        // converts through the drawn transforms its layers hold.
        const auto center =
            window
                ? host->convertDrawnPointToView(
                      {rect.origin.x + rect.size.width * 0.5, rect.origin.y + rect.size.height * 0.5}, window
                  )
                : std::optional(host->center());
        if (center) {
            const auto scene = window ? window->windowScene() : nullptr;
            const int maxFramesPerSecond = std::max(120, scene ? scene->maximumFramesPerSecond() : 120);
            // A rate switch on a variable-refresh display (such as 60 Hz settling switching to 120 Hz on a
            // repeated press) can fire a second callback targeting nearly the same presentation time.
            // Sampling VelocityIntegrator's fixed-weight position EMA across a sub-refresh delta divides its
            // accumulated lag by dt^2 and creates a phantom acceleration spike.
            const double minimumSampleInterval = 0.4 / maxFramesPerSecond;
            if (!movementSampleTime_ || timestamp - *movementSampleTime_ >= minimumSampleInterval) {
                movement = integrator_.sample(*center, timestamp);
                movementSampleTime_ = timestamp;
                // The integrator's smoothing decays toward zero without reaching it. Residue below a
                // thousandth of a point per second (or per second squared) cannot move the target
                // visibly; treating it as rest lets the springs land on identity exactly, so a held,
                // motionless view stops reporting changed output every tick.
                const auto rest = [](ipr::Point &value) {
                    if (std::abs(value.x) < 1e-3 && std::abs(value.y) < 1e-3) {
                        value = {};
                    }
                };
                rest(movement.velocity);
                rest(movement.acceleration);
                lastMovement_ = movement;
            } else {
                movement = lastMovement_;
            }
        }
    }
    const auto size = modelSize_.value_or(host->bounds().size);
    const auto s = specification(size, variant_);
    if (variant_ == FlexVariant::Menu) {
        // For the menu variant a changed pan animates translationY toward the translation with
        // trackingDampingRatio 0.548 and trackingResponse 0.574, no retarget impulse; its velocity drives
        // the pulse.
        Spring::fromResponse(0.574, 0.548).update(pulsePosition_, pulseVelocity_, translation_.y, dt);
    }
    const bool rested = animation_.advance(dt);
    const auto desired = target(
        size,
        variant_,
        sources_,
        translation_,
        internalTranslation_,
        movement,
        active_,
        liftEnabled_,
        flexEnabled_,
        pulseVelocity_,
        host->outermostLayer()->anchorPoint().y
    );
    const bool settled =
        !animation_.retarget(desired, springForVariant(size, variant_, active_), s.retargetImpulse) && rested;
    if (!active_ && settled) {
        animation_.reset();
    }
    updateGlow(dt);
    applyUpdate();
    if (active_ && dt > 0) {
        contactSampled_ = true;
        if (releaseAfterSample_) {
            releaseAfterSample_ = false;
            deactivate();
        }
    }
    const bool pending = active_ || !settled || glow_ != nullptr;
    if (!pending) {
        timestamp_.reset();
    }
    return pending;
}
} // namespace uiui
