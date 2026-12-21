//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Animation/ViewAnimation/Internal/ViewAnimationState.h"
#include "Source/Animation/ViewAnimation/InProcessAnimationHost.h"
#include "UiUi/Views/View/View.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include "Scene/InterpolatedContent.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace uiui {
namespace {
thread_local std::vector<detail::ViewAnimationState *> captureStack;
thread_local bool applyingValues = false;
thread_local bool captureDisabled = false;

// The model value of a property animated additively: the value last set, in a block or not. Running
// additive animations add their offsets to it.
struct AdditiveModel {
    std::weak_ptr<View> view;
    detail::AnimatedProperty property;
    detail::AnimatedValue value;
};

thread_local std::vector<AdditiveModel> additiveModels;

AdditiveModel *additiveModel(const View &view, detail::AnimatedProperty property) {
    std::erase_if(additiveModels, [](const AdditiveModel &model) { return model.view.expired(); });
    for (auto &model : additiveModels) {
        if (model.view.lock().get() == &view && model.property == property) {
            return &model;
        }
    }
    return nullptr;
}

void setAdditiveModel(View &view, detail::AnimatedProperty property, detail::AnimatedValue value) {
    if (auto *model = additiveModel(view, property)) {
        model->value = std::move(value);
        return;
    }
    additiveModels.push_back({view.shared_from_this(), property, std::move(value)});
}

void clearAdditiveModel(const View &view, detail::AnimatedProperty property) {
    std::erase_if(additiveModels, [&](const AdditiveModel &model) {
        return model.view.expired() || (model.view.lock().get() == &view && model.property == property);
    });
}

class ValueApplication {
    public:
    ValueApplication() : previous_(std::exchange(applyingValues, true)) {}

    ~ValueApplication() {
        applyingValues = previous_;
    }

    private:
    bool previous_;
};

class CaptureSuspension {
    public:
    CaptureSuspension() : previous_(std::move(captureStack)) {
        captureStack.clear();
    }

    ~CaptureSuspension() {
        captureStack = std::move(previous_);
    }

    private:
    std::vector<detail::ViewAnimationState *> previous_;
};

bool isAffine(const ipr::Transform3D &transform) {
    return transform.isFinite() && transform.isAffine();
}

struct AffineComponents {
    double rotation_;
    double scaleX_;
    double scaleY_;
    double shear_;
};

AffineComponents decompose(const ipr::Transform3D &transform) {
    const double scaleX = std::hypot(transform.m11, transform.m12);
    if (scaleX < 1e-12) {
        return {std::atan2(-transform.m21, transform.m22), 0, std::hypot(transform.m21, transform.m22), 0};
    }
    return {
        std::atan2(transform.m12, transform.m11),
        scaleX,
        (transform.m11 * transform.m22 - transform.m12 * transform.m21) / scaleX,
        (transform.m11 * transform.m21 + transform.m12 * transform.m22) / scaleX
    };
}

ipr::Transform3D interpolate(const ipr::Transform3D &from, const ipr::Transform3D &to, double progress) {
    const auto a = decompose(from);
    const auto b = decompose(to);
    const double angle =
        a.rotation_ + std::remainder(b.rotation_ - a.rotation_, 2 * std::numbers::pi) * progress;
    const double scaleX = std::lerp(a.scaleX_, b.scaleX_, progress);
    const double scaleY = std::lerp(a.scaleY_, b.scaleY_, progress);
    const double shear = std::lerp(a.shear_, b.shear_, progress);
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    ipr::Transform3D result;
    result.m11 = c * scaleX;
    result.m12 = s * scaleX;
    result.m21 = c * shear - s * scaleY;
    result.m22 = s * shear + c * scaleY;
    result.m41 = std::lerp(from.m41, to.m41, progress);
    result.m42 = std::lerp(from.m42, to.m42, progress);
    return result;
}

detail::AnimatedValue
interpolate(const detail::AnimatedValue &from, const detail::AnimatedValue &to, double progress) {
    if (progress == 0) {
        return from;
    }
    if (progress == 1) {
        return to;
    }
    return std::visit(
        [&](const auto &a) -> detail::AnimatedValue {
            using T = std::decay_t<decltype(a)>;
            const auto &b = std::get<T>(to);
            if constexpr (std::is_same_v<T, double>) {
                return std::lerp(a, b, progress);
            } else if constexpr (std::is_same_v<T, ipr::Point>) {
                return ipr::Point{std::lerp(a.x, b.x, progress), std::lerp(a.y, b.y, progress)};
            } else if constexpr (std::is_same_v<T, ipr::Rect>) {
                return ipr::Rect{
                    std::lerp(a.origin.x, b.origin.x, progress),
                    std::lerp(a.origin.y, b.origin.y, progress),
                    std::lerp(a.size.width, b.size.width, progress),
                    std::lerp(a.size.height, b.size.height, progress)
                };
            } else if constexpr (std::is_same_v<T, Color>) {
                // Colors are resolved to components before interpolation.
                return progress < 1 ? a : b;
            } else if constexpr (std::is_same_v<T, std::shared_ptr<ipr::LayerContent>>) {
                // An animation of `contents` shows the images' interpolation.
                return ipr::interpolateContents(a, b, progress);
            } else if constexpr (std::is_same_v<T, ipr::Color>) {
                const auto channel = [&](float x, float y) {
                    return static_cast<float>(
                        std::clamp(std::lerp(double(x), double(y), progress), 0.0, 1.0)
                    );
                };
                return ipr::Color{
                    channel(a.red, b.red),
                    channel(a.green, b.green),
                    channel(a.blue, b.blue),
                    channel(a.alpha, b.alpha)
                };
            } else {
                return interpolate(a, b, progress);
            }
        },
        from
    );
}

// Solves for the natural frequency of a unit-mass spring whose decay envelope reaches
// the settling threshold at `duration`, accounting for normalized initial velocity.
Spring springForDuration(double duration, double ratio, double velocity) {
    constexpr double settlingThreshold = 0.001;
    ratio = std::clamp(ratio, 1e-7, 1.0);
    const double time = std::clamp(duration, 0.01, 10.0);
    const double sine = std::sqrt(1.0 - ratio * ratio);
    const double dampedTime = ratio * time;
    const auto envelopeRatio = [&](double frequency) {
        return (frequency * ratio - velocity) / (frequency * sine);
    };
    const auto residual = [&](double frequency) {
        if (ratio >= 1.0) {
            const double delta = frequency - velocity;
            const double target = delta < 0.0 ? -settlingThreshold : settlingThreshold;
            return (delta * time + 1.0) * std::exp(-time * frequency) - target;
        }
        return settlingThreshold - std::abs(std::exp(-dampedTime * frequency) * envelopeRatio(frequency));
    };
    const auto derivative = [&](double frequency) {
        if (ratio >= 1.0) {
            return (time * time) * (velocity - frequency) * std::exp(-frequency * time);
        }
        const double squared = frequency * frequency;
        const double value = std::exp(-dampedTime * frequency) * envelopeRatio(frequency);
        const double numerator =
            velocity + frequency * (velocity * dampedTime) - squared * (ratio * ratio * time);
        const double signedNumerator = value <= 0.0 ? numerator : -numerator;
        return signedNumerator / (squared * sine * std::exp(frequency * dampedTime));
    };
    double frequency = 0.0;
    const auto solve = [&](double initialMultiplier, int maxIterations) {
        double current = initialMultiplier / time;
        double previousStep = 0.0;
        for (int iteration = 0; iteration < maxIterations; ++iteration) {
            const double slope = derivative(current);
            if (!std::isfinite(slope) || slope == 0.0) {
                return false;
            }
            const double next = current - residual(current) / slope;
            frequency = next;
            if (!std::isfinite(next)) {
                return false;
            }
            if (iteration >= 2 && std::abs(next - current) <= settlingThreshold) {
                return previousStep <= 100.0;
            }
            previousStep = current - next;
            current = next;
        }
        return true;
    };
    if (!solve(5.0, 12)) {
        solve(1.0, 20);
    }
    if (!std::isfinite(frequency) || frequency == 0.0) {
        throw std::invalid_argument("Spring parameters do not produce a finite decaying response");
    }
    return Spring::fromPhysical(1.0, frequency * frequency, 2.0 * ratio * std::abs(frequency));
}

double springDuration(const Spring &spring, double velocity) {
    constexpr double settlingThreshold = 0.001;
    const double logThreshold = -std::log(settlingThreshold);
    const double naturalFrequency = std::sqrt(spring.stiffness() / spring.mass());
    const double ratio = spring.damping() / (2.0 * std::sqrt(spring.stiffness() * spring.mass()));
    if (ratio < 1.0) {
        const double decay = naturalFrequency * ratio;
        const double coefficient =
            std::abs((decay - velocity) / (naturalFrequency * std::sqrt(1.0 - ratio * ratio)));
        if (coefficient < 1e-7) {
            return logThreshold / decay;
        }
        return std::max(-std::log(settlingThreshold / (coefficient + 1.0)) / decay, 0.0);
    }
    // Solve |1 + (w0 - v0) * t| * exp(-w0 * t) = settlingThreshold for the final settling time.
    const double delta = naturalFrequency - velocity;
    if (std::abs(delta) < 1e-12) {
        return logThreshold / naturalFrequency;
    }
    double t = logThreshold / naturalFrequency;
    if (delta < 0.0) {
        const double zeroCrossing = -1.0 / delta;
        const double lobePeak = zeroCrossing + 1.0 / naturalFrequency;
        const double lobeHeight = std::abs(1.0 + delta * lobePeak) * std::exp(-naturalFrequency * lobePeak);
        if (lobeHeight >= settlingThreshold) {
            t = std::max(lobePeak + 1.0 / naturalFrequency, t);
        } else {
            t = std::min(t, zeroCrossing * 0.5);
        }
    }
    for (int iteration = 0; iteration < 16; ++iteration) {
        const double linear = 1.0 + delta * t;
        if (linear == 0.0) {
            break;
        }
        const double error = std::log(std::abs(linear)) - naturalFrequency * t + logThreshold;
        const double slope = delta / linear - naturalFrequency;
        if (std::abs(error) < 1e-12 || slope == 0.0) {
            break;
        }
        t = std::max(0.0, t - error / slope);
    }
    return t;
}

double springProgress(const Spring &spring, double velocity, double time) {
    return spring.value(1.0, velocity, time);
}

std::vector<double> components(const detail::AnimatedValue &value) {
    return std::visit(
        [](const auto &a) -> std::vector<double> {
            using T = std::decay_t<decltype(a)>;
            if constexpr (std::is_same_v<T, double>) {
                return {a};
            } else if constexpr (std::is_same_v<T, ipr::Point>) {
                return {a.x, a.y};
            } else if constexpr (std::is_same_v<T, ipr::Rect>) {
                return {a.origin.x, a.origin.y, a.size.width, a.size.height};
            } else if constexpr (std::is_same_v<T, ipr::Color>) {
                return {a.red, a.green, a.blue, a.alpha};
            } else if constexpr (std::is_same_v<T, ipr::Transform3D>) {
                const auto parts = decompose(a);
                return {
                    parts.rotation_, parts.scaleX_, parts.scaleY_, parts.shear_, a.m41, a.m42
                };
            } else {
                return {};
            }
        },
        value
    );
}

detail::AnimatedValue composed(const detail::AnimatedValue &like, const std::vector<double> &c) {
    return std::visit(
        [&](const auto &a) -> detail::AnimatedValue {
            using T = std::decay_t<decltype(a)>;
            if constexpr (std::is_same_v<T, double>) {
                return c[0];
            } else if constexpr (std::is_same_v<T, ipr::Point>) {
                return ipr::Point{c[0], c[1]};
            } else if constexpr (std::is_same_v<T, ipr::Rect>) {
                return ipr::Rect{c[0], c[1], c[2], c[3]};
            } else if constexpr (std::is_same_v<T, ipr::Color>) {
                const auto channel = [](double x) { return static_cast<float>(std::clamp(x, 0.0, 1.0)); };
                return ipr::Color{channel(c[0]), channel(c[1]), channel(c[2]), channel(c[3])};
            } else if constexpr (std::is_same_v<T, ipr::Transform3D>) {
                const double cosine = std::cos(c[0]);
                const double sine = std::sin(c[0]);
                ipr::Transform3D result;
                result.m11 = cosine * c[1];
                result.m12 = sine * c[1];
                result.m21 = cosine * c[3] - sine * c[2];
                result.m22 = sine * c[3] + cosine * c[2];
                result.m41 = c[4];
                result.m42 = c[5];
                return result;
            } else {
                return like;
            }
        },
        like
    );
}

void validateTime(double time) {
    if (!std::isfinite(time) || time < 0) {
        throw std::invalid_argument("Animation time must be finite and nonnegative");
    }
}
} // namespace

ViewAnimation::ViewAnimation(std::shared_ptr<detail::ViewAnimationState> state) : state_(state) {}

bool ViewAnimation::isRunning() const {
    const auto state = state_.lock();
    return state && state->isRunning();
}

void ViewAnimation::cancel() const {
    if (const auto state = state_.lock()) {
        state->stop(false);
    }
}

void ViewAnimation::finish() const {
    if (const auto state = state_.lock()) {
        state->stop(true);
    }
}

double ViewAnimation::progress(AnimationCurve curve, double fraction) {
    if (!std::isfinite(fraction)) {
        throw std::invalid_argument("Animation fraction must be finite");
    }
    fraction = std::clamp(fraction, 0.0, 1.0);
    // Standard cubic Bezier control points (x1, y1) and (x2, y2).
    double x1 = 0;
    double y1 = 0;
    double x2 = 1;
    double y2 = 1;
    switch (curve) {
        case AnimationCurve::Linear:
            return fraction;
        case AnimationCurve::EaseInOut:
            x1 = 0.42;
            x2 = 0.58;
            break;
        case AnimationCurve::EaseIn:
            x1 = 0.42;
            break;
        case AnimationCurve::EaseOut:
            x2 = 0.58;
            break;
        case AnimationCurve::Default:
            x1 = 0.25;
            y1 = 0.1;
            x2 = 0.25;
            break;
        default:
            throw std::invalid_argument("Unknown animation curve");
    }
    if (fraction == 0 || fraction == 1) {
        return fraction;
    }
    const auto bezier = [](double a, double b, double t) {
        const double inverse = 1 - t;
        return 3 * inverse * inverse * t * a + 3 * inverse * t * t * b + t * t * t;
    };
    // Solve x(t)=time; evaluating y(time) would produce the wrong timing curve.
    double low = 0;
    double high = 1;
    for (int i = 0; i < 48; ++i) {
        const double t = (low + high) * 0.5;
        if (bezier(x1, x2, t) < fraction) {
            low = t;
        } else {
            high = t;
        }
    }
    return bezier(y1, y2, (low + high) * 0.5);
}

ViewAnimation View::animate(
    double duration, const std::function<void()> &animations, ViewAnimation::Completion completion
) {
    return animate(duration, 0, {}, animations, std::move(completion));
}

ViewAnimation View::animate(
    double duration,
    double delay,
    AnimationOptions options,
    const std::function<void()> &animations,
    ViewAnimation::Completion completion
) {
    return ViewAnimation(
        detail::ViewAnimationState::capture(
            duration, delay, options, {}, 0, animations, std::move(completion)
        )
    );
}

ViewAnimation View::animate(
    double duration,
    double delay,
    double dampingRatio,
    double initialSpringVelocity,
    AnimationOptions options,
    const std::function<void()> &animations,
    ViewAnimation::Completion completion
) {
    validateTime(duration);
    if (!std::isfinite(dampingRatio) || dampingRatio < 0 || dampingRatio > 1) {
        throw std::invalid_argument("Animation damping ratio must be in [0, 1]");
    }
    if (!std::isfinite(initialSpringVelocity)) {
        throw std::invalid_argument("Spring velocity must be finite");
    }
    const auto spring = springForDuration(duration, dampingRatio, initialSpringVelocity);
    return ViewAnimation(
        detail::ViewAnimationState::capture(
            duration, delay, options, spring, initialSpringVelocity, animations, std::move(completion)
        )
    );
}

ViewAnimation View::animateSpring(
    double springDuration,
    double bounce,
    double initialSpringVelocity,
    double delay,
    AnimationOptions options,
    const std::function<void()> &animations,
    ViewAnimation::Completion completion
) {
    validateTime(springDuration);
    if (!std::isfinite(bounce) || bounce <= -1 || bounce >= 1) {
        throw std::invalid_argument("Animation bounce must be in (-1, 1)");
    }
    if (!std::isfinite(initialSpringVelocity)) {
        throw std::invalid_argument("Spring velocity must be finite");
    }
    const Spring parameters(std::max(springDuration, 0.001), bounce);
    const auto spring = parameters;
    // Perceptual duration describes the spring, not its physical settling time.
    double settling = uiui::springDuration(spring, initialSpringVelocity);
    if (!std::isfinite(settling) || settling <= 0) {
        settling = springDuration;
    }
    return ViewAnimation(
        detail::ViewAnimationState::capture(
            springDuration == 0 ? 0 : settling,
            delay,
            options,
            spring,
            initialSpringVelocity,
            animations,
            std::move(completion)
        )
    );
}

ViewAnimation detail_animateInProcess(std::shared_ptr<detail::ViewAnimationState> state) {
    return ViewAnimation(std::move(state));
}

namespace detail {
ViewAnimation animateUsingSpringBehavior(
    SpringAnimationBehavior behavior,
    bool tracking,
    const std::function<void()> &animations,
    ViewAnimation::Completion completion
) {
    // `tracking` selects AnimationKit's tracking spring parameters, which UiUi does not model.
    (void)tracking;
    return detail_animateInProcess(
        ViewAnimationState::captureInProcess(
            behavior.dampingRatio, behavior.response, animations, std::move(completion)
        )
    );
}

ViewAnimation animateUsingSpringWithDampingRatio(
    double dampingRatio,
    double response,
    bool tracking,
    const std::function<void()> &animations,
    ViewAnimation::Completion completion
) {
    // The smoothing, projection and retarget-impulse arguments of the full selector are zero for
    // UiUi's callers and are not modelled.
    (void)tracking;
    return detail_animateInProcess(
        ViewAnimationState::captureInProcess(dampingRatio, response, animations, std::move(completion))
    );
}
} // namespace detail

void View::performWithoutAnimation(const std::function<void()> &changes) {
    detail::ViewAnimationState::withoutAnimation(changes);
}

void View::setCenter(ipr::Point center) {
    const auto lifetime = shared_from_this();
    detail::ViewAnimationState::record(*this, detail::AnimatedProperty::Center, this->center(), center);
    outermostLayer()->setPosition(center);
    detail::ViewAnimationState::presentRunningAnimation(*this, detail::AnimatedProperty::Center);
}

void View::setAlpha(double alpha) {
    const auto lifetime = shared_from_this();
    detail::ViewAnimationState::record(*this, detail::AnimatedProperty::Alpha, this->alpha(), alpha);
    outermostLayer()->setOpacity(alpha);
    detail::ViewAnimationState::presentRunningAnimation(*this, detail::AnimatedProperty::Alpha);
}

// UIViewAnimationState answers from the keys Core Animation animates, which leave out `contents`.
bool View::shouldAnimateProperty(AnimatableProperty property) const {
    return property != AnimatableProperty::Contents;
}

void View::setLayerContents(std::shared_ptr<ipr::LayerContent> contents) {
    if (contents == layer_->content() &&
        !detail::ViewAnimationState::targetValue(*this, AnimatableProperty::Contents)) {
        return;
    }
    const auto lifetime = shared_from_this();
    // The action for `contents` animates from the displayed image.
    detail::ViewAnimationState::record(
        *this, detail::AnimatedProperty::Contents, layer_->content(), contents
    );
    layer_->setContent(std::move(contents));
    detail::ViewAnimationState::presentRunningAnimation(*this, detail::AnimatedProperty::Contents);
}

void View::setBackgroundColor(Color color) {
    const auto lifetime = shared_from_this();
    // An interrupted animation continues from the displayed color, which is fixed; otherwise the
    // animation starts from the previous color and resolves it with the current traits.
    const bool animating =
        std::any_of(propertyAnimations_.begin(), propertyAnimations_.end(), [&](const auto &animation) {
            return animation->affects(*this, detail::AnimatedProperty::BackgroundColor);
        });
    detail::ViewAnimationState::record(
        *this,
        detail::AnimatedProperty::BackgroundColor,
        animating ? Color(layer_->backgroundColor()) : backgroundColor_,
        color
    );
    backgroundColor_ = std::move(color);
    layer_->setBackgroundColor(backgroundColor_.components(traitCollection_));
    detail::ViewAnimationState::presentRunningAnimation(*this, detail::AnimatedProperty::BackgroundColor);
}

namespace detail {
std::shared_ptr<ViewAnimationState> ViewAnimationState::capture(
    double duration,
    double delay,
    AnimationOptions options,
    std::optional<Spring> spring,
    double velocity,
    const std::function<void()> &animations,
    ViewAnimation::Completion completion
) {
    validateTime(duration);
    validateTime(delay);
    ViewAnimation::progress(options.curve(), 0);
    if (!std::isfinite(velocity) || !animations) {
        throw std::invalid_argument("Animation requires a changes callback and finite velocity");
    }
    auto state = std::make_shared<ViewAnimationState>();
    if (!captureDisabled && !captureStack.empty() && !captureStack.back()->inProcess_) {
        const auto &parent = *captureStack.back();
        if (!options.overridesInheritedDuration()) {
            duration = parent.duration_;
        }
        if (!options.overridesInheritedCurve()) {
            options = AnimationOptions(
                parent.options_.curve(),
                options.repeatCount(),
                options.autoreverses(),
                options.overridesInheritedDuration(),
                options.overridesInheritedCurve(),
                options.beginsFromCurrentState()
            );
            spring = parent.spring_;
            velocity = parent.velocity_;
        }
    }
    state->duration_ = duration;
    state->delay_ = delay;
    state->options_ = options;
    state->spring_ = spring;
    state->velocity_ = velocity;
    state->completion_ = std::move(completion);
    captureStack.push_back(state.get());
    try {
        animations();
    } catch (...) {
        captureStack.pop_back();
        // Restore supported properties, release captures, and propagate the error.
        for (const auto &track : state->tracks_) {
            apply(track, track.from_, true);
        }
        state->running_ = false;
        state->completion_ = {};
        throw;
    }
    captureStack.pop_back();
    // The model of an additively animated property takes the new value once the block commits: as an
    // animation's target, or, for a block without duration, as a plain change that the running additive
    // animations keep adding to.
    const bool animates = duration != 0 && !state->tracks_.empty();
    for (const auto &track : state->tracks_) {
        const auto view = track.view_.lock();
        if (!track.additive_ || !view) {
            continue;
        }
        const bool othersRun = std::any_of(
            view->propertyAnimations_.begin(), view->propertyAnimations_.end(), [&](const auto &other) {
                return other->running_ && !other->inProcess_ &&
                       std::any_of(other->tracks_.begin(), other->tracks_.end(), [&](const Track &candidate) {
                           return candidate.additive_ && candidate.property_ == track.property_ &&
                                  candidate.view_.lock() == view;
                       });
            }
        );
        if (animates || othersRun) {
            // A change without animation after the block set the property is the model value.
            setAdditiveModel(*view, track.property_, track.model_.value_or(track.to_));
        } else {
            clearAdditiveModel(*view, track.property_);
        }
    }
    if (!animates) {
        state->complete(true);
        return state;
    }
    // Core Animation begins the animations when the transaction commits: they run from the host's
    // clock now, not from the next display update. A scene without a clock starts them at its next
    // update.
    for (const auto &track : state->tracks_) {
        const auto view = track.view_.lock();
        const auto window = view ? view->window() : nullptr;
        const auto scene = window ? window->windowScene() : nullptr;
        if (const auto now = scene ? scene->currentMediaTime() : std::nullopt) {
            state->start_ = *now;
            break;
        }
    }
    for (const auto &track : state->tracks_) {
        if (track.additive_) {
            state->applyAdditive(track);
        } else {
            apply(track, track.from_);
        }
        if (const auto view = track.view_.lock()) {
            if (std::find(view->propertyAnimations_.begin(), view->propertyAnimations_.end(), state) ==
                view->propertyAnimations_.end()) {
                view->propertyAnimations_.push_back(state);
            }
            view->setNeedsAnimationUpdate();
        }
    }
    return state;
}

bool ViewAnimationState::shouldAnimateAdditively(
    const View &view, AnimatedProperty property, const AnimatedValue &to
) {
    // _isAdditivelyAnimatableKeyForLayer: bounds, position, contentsRect, contentsCenter, cornerRadius,
    // and transform while it is affine; UiUi's view animations have bounds, center and transform of these.
    switch (property) {
        case AnimatedProperty::Bounds:
        case AnimatedProperty::Center:
            break;
        case AnimatedProperty::Transform:
            if (!isAffine(std::get<ipr::Transform3D>(to))) {
                return false;
            }
            break;
        default:
            return false;
    }
    // …and no running animation of the key path that is not additive or that repeats.
    for (const auto &state : view.propertyAnimations_) {
        if (!state->running_ || state->inProcess_) {
            continue;
        }
        for (const auto &track : state->tracks_) {
            if (track.view_.lock().get() == &view && track.property_ == property &&
                (!track.additive_ || state->options_.repeatCount() != 1 || state->options_.autoreverses())) {
                return false;
            }
        }
    }
    return true;
}

void ViewAnimationState::applyAdditive(const Track &track) const {
    const auto view = track.view_.lock();
    if (!view) {
        return;
    }
    // The model takes the new value, and the animation runs from (from − to) to 0 beside the running ones;
    // Core Animation adds every additive animation to the model value.
    std::vector<const ViewAnimationState *> states;
    for (const auto &state : view->propertyAnimations_) {
        states.push_back(state.get());
    }
    if (std::find(states.begin(), states.end(), this) == states.end()) {
        states.push_back(this);
    }
    const Track *newest = nullptr;
    std::vector<std::pair<const Track *, double>> running;
    for (const auto *state : states) {
        if (!state->running_ || state->inProcess_) {
            continue;
        }
        for (const auto &candidate : state->tracks_) {
            if (candidate.additive_ && candidate.property_ == track.property_ &&
                candidate.view_.lock() == view) {
                newest = &candidate;
                running.emplace_back(&candidate, state->progress_);
            }
        }
    }
    if (!newest) {
        return;
    }
    const auto *model = additiveModel(*view, track.property_);
    const auto modelValue = model ? model->value : newest->to_;
    auto sum = components(modelValue);
    for (const auto &[candidate, progress] : running) {
        const auto from = components(candidate->from_);
        const auto to = components(candidate->to_);
        for (size_t index = 0; index < sum.size(); ++index) {
            double delta = from[index] - to[index];
            if (track.property_ == AnimatedProperty::Transform && index == 0) {
                delta = std::remainder(delta, 2 * std::numbers::pi);
            }
            sum[index] += delta * (1 - progress);
        }
    }
    apply(track, composed(modelValue, sum));
}

void ViewAnimationState::settleAdditive(const Track &track, const AnimatedValue &value, bool finished) const {
    const auto view = track.view_.lock();
    if (!view) {
        return;
    }
    for (const auto &state : view->propertyAnimations_) {
        if (state.get() == this || !state->running_ || state->inProcess_) {
            continue;
        }
        for (const auto &candidate : state->tracks_) {
            if (candidate.additive_ && candidate.property_ == track.property_ &&
                candidate.view_.lock() == view) {
                state->applyAdditive(candidate);
                return;
            }
        }
    }
    // A finished animation leaves the model value; a cancelled one the value it shows.
    const auto *model = additiveModel(*view, track.property_);
    apply(track, model && finished ? model->value : value, true);
    clearAdditiveModel(*view, track.property_);
}

std::shared_ptr<ViewAnimationState> ViewAnimationState::captureInProcess(
    double dampingRatio,
    double response,
    const std::function<void()> &animations,
    ViewAnimation::Completion completion
) {
    if (!animations || !std::isfinite(dampingRatio) || dampingRatio < 0 || !std::isfinite(response) ||
        response < 0) {
        throw std::invalid_argument(
            "A spring behavior needs a changes callback, a finite damping ratio and response"
        );
    }
    auto state = std::make_shared<ViewAnimationState>();
    state->inProcess_ = true;
    state->dampingRatio_ = dampingRatio;
    state->response_ = response;
    state->duration_ = response;
    state->completion_ = std::move(completion);
    captureStack.push_back(state.get());
    try {
        animations();
    } catch (...) {
        captureStack.pop_back();
        for (const auto &track : state->tracks_) {
            apply(track, track.from_, true);
        }
        state->running_ = false;
        state->completion_ = {};
        throw;
    }
    captureStack.pop_back();
    if (response == 0 || state->tracks_.empty()) {
        for (const auto &track : state->tracks_) {
            apply(track, track.to_, true);
        }
        state->complete(true);
        return state;
    }
    for (const auto &track : state->tracks_) {
        const auto view = track.view_.lock();
        const auto window = view ? view->window() : nullptr;
        const auto scene = window ? window->windowScene() : nullptr;
        if (const auto now = scene ? scene->currentMediaTime() : std::nullopt) {
            state->start_ = *now;
            break;
        }
    }
    for (auto &track : state->tracks_) {
        state->startInProcessTrack(track, std::move(track.springs_));
        apply(track, track.from_);
        if (const auto view = track.view_.lock()) {
            if (std::find(view->propertyAnimations_.begin(), view->propertyAnimations_.end(), state) ==
                view->propertyAnimations_.end()) {
                view->propertyAnimations_.push_back(state);
            }
            view->setNeedsAnimationUpdate();
        }
    }
    return state;
}

void ViewAnimationState::startInProcessTrack(
    Track &track, std::vector<animationKit::SpringAnimationState> running
) {
    const auto view = track.view_.lock();
    const double scale =
        view && view->traitCollection().displayScale > 0 ? view->traitCollection().displayScale : 1;
    const double pixel = animationKit::settling::scaledFloat(scale);
    switch (track.property_) {
        case AnimatedProperty::Alpha:
        case AnimatedProperty::BackgroundColor:
            track.epsilonSquared_ = 0.01 * 0.01;
            break;
        case AnimatedProperty::Transform:
            track.epsilonSquared_ = pixel;
            track.transformEpsilonSquared_ = 0.001 * 0.001;
            break;
        default:
            track.epsilonSquared_ = pixel;
            break;
    }
    const auto from = components(resolved(track, track.from_));
    auto to = components(resolved(track, track.to_));
    if (running.size() != to.size()) {
        running.clear();
        for (const double value : from) {
            running.emplace_back(value);
        }
    }
    if (track.property_ == AnimatedProperty::Transform && !to.empty()) {
        // The shortest turn from the presented rotation.
        const double current = running[0].presented();
        to[0] = current + std::remainder(to[0] - current, 2 * std::numbers::pi);
    }
    for (size_t index = 0; index < to.size(); ++index) {
        running[index].setTarget(to[index], dampingRatio_, response_);
    }
    track.springs_ = std::move(running);
}

void ViewAnimationState::advanceInProcess(double timestamp) {
    if (!start_) {
        start_ = timestamp;
    }
    const double previous = lastTimestamp_.value_or(*start_);
    lastTimestamp_ = timestamp;
    const double dt = std::max(0.0, timestamp - previous);
    const auto lifetime = shared_from_this();
    std::vector<Track> settled;
    for (auto &track : tracks_) {
        if (track.view_.expired()) {
            continue;
        }
        bool moving = false;
        std::vector<double> presented;
        for (size_t index = 0; index < track.springs_.size(); ++index) {
            const bool rotationOrScale = track.property_ == AnimatedProperty::Transform && index < 4;
            moving |= track.springs_[index].advance(
                dt, rotationOrScale ? track.transformEpsilonSquared_ : track.epsilonSquared_
            );
            presented.push_back(track.springs_[index].presented());
        }
        if (!running_) {
            return;
        }
        if (moving) {
            apply(track, composed(resolved(track, track.to_), presented));
        } else {
            settled.push_back(track);
        }
    }
    for (const auto &track : settled) {
        apply(track, track.to_, true);
        const auto view = track.view_.lock();
        std::erase_if(tracks_, [&](const Track &candidate) {
            return candidate.view_.lock() == view && candidate.property_ == track.property_;
        });
        // A view none of the remaining tracks animates no longer runs this animation: complete only reaches
        // the views of the tracks left, and a view keeping the settled animation would report pending
        // animations (View::hasPendingAnimations) and keep its host's display updates coming.
        if (view && std::none_of(tracks_.begin(), tracks_.end(), [&](const Track &candidate) {
                return candidate.view_.lock() == view;
            })) {
            std::erase(view->propertyAnimations_, lifetime);
        }
    }
    if (std::none_of(tracks_.begin(), tracks_.end(), [](const Track &track) {
            return !track.view_.expired();
        })) {
        complete(true);
    }
}

void ViewAnimationState::presentRunningAnimation(View &view, AnimatedProperty property) {
    if (applyingValues || !(captureDisabled || captureStack.empty())) {
        return;
    }
    const bool hasAdditiveModel = additiveModel(view, property) != nullptr;
    const auto states = view.propertyAnimations_;
    for (const auto &state : states) {
        if (!state->running_ || state->inProcess_) {
            continue;
        }
        for (const auto &track : state->tracks_) {
            if (track.property_ != property || track.view_.lock().get() != &view) {
                continue;
            }
            if (!track.additive_) {
                apply(
                    track,
                    interpolate(resolved(track, track.from_), resolved(track, track.to_), state->progress_)
                );
                return;
            }
            if (hasAdditiveModel) {
                state->applyAdditive(track);
                return;
            }
        }
    }
}

void ViewAnimationState::record(View &view, AnimatedProperty property, AnimatedValue from, AnimatedValue to) {
    if (applyingValues) {
        return;
    }
    // A property the view does not animate changes at once inside a scope, as UIKit finds no action
    // for it.
    const bool disabled = captureDisabled || !view.shouldAnimateProperty(property);
    if (!disabled && !captureStack.empty() && property == AnimatedProperty::Transform &&
        (!isAffine(std::get<ipr::Transform3D>(from)) || !isAffine(std::get<ipr::Transform3D>(to)))) {
        throw std::invalid_argument("View animations support finite 2D affine transforms");
    }
    if (disabled || captureStack.empty()) {
        bool additiveAnimationStays = false;
        bool animationStays = false;
        for (auto *scope : captureStack) {
            for (auto &track : scope->tracks_) {
                if (track.property_ != property || track.view_.lock().get() != &view) {
                    continue;
                }
                if (track.additive_) {
                    track.model_ = to;
                    additiveAnimationStays = true;
                } else {
                    track.to_ = to;
                    animationStays = true;
                }
            }
        }
        // A running animation that is not additive stays too, and heads for the new model value. UIKit
        // gives it a fromValue alone, and Core Animation interpolates such an animation from it to the
        // layer's model value at every frame. In-process springs follow their own rule below.
        for (const auto &state : view.propertyAnimations_) {
            if (!state->running_ || state->inProcess_) {
                continue;
            }
            for (auto &track : state->tracks_) {
                if (!track.additive_ && track.property_ == property && track.view_.lock().get() == &view) {
                    track.to_ = to;
                    animationStays = true;
                }
            }
        }
        if (animationStays) {
            return;
        }
        const bool running = std::any_of(
            view.propertyAnimations_.begin(), view.propertyAnimations_.end(), [&](const auto &state) {
                return !state->inProcess_ &&
                       std::any_of(state->tracks_.begin(), state->tracks_.end(), [&](const Track &track) {
                           return state->running_ && track.additive_ && track.property_ == property &&
                                  track.view_.lock().get() == &view;
                       });
            }
        );
        if (running) {
            setAdditiveModel(view, property, to);
        }
        if (running || additiveAnimationStays) {
            return;
        }
    }
    const bool inProcessCapture = !disabled && !captureStack.empty() && captureStack.back()->inProcess_;
    const bool coreAnimationCapture = !disabled && !captureStack.empty() && !captureStack.back()->inProcess_;
    const bool additive = coreAnimationCapture && shouldAnimateAdditively(view, property, to);
    // The animation runs from the layer's model value (valueForKeyPath:), the presented value only when it
    // starts from the current state.
    if (coreAnimationCapture && (additive || !captureStack.back()->options_.beginsFromCurrentState())) {
        if (const auto model = targetValue(view, property)) {
            from = *model;
        }
    }
    std::vector<animationKit::SpringAnimationState> running;
    for (;;) {
        // An additive animation runs beside the running ones; any other replaces them. A completion run
        // by a replacement can start another animation of the property, so the search starts over.
        const auto found = std::find_if(
            view.propertyAnimations_.begin(), view.propertyAnimations_.end(), [&](const auto &state) {
                return state->affects(view, property) && (state->inProcess_ || !additive);
            }
        );
        if (found == view.propertyAnimations_.end()) {
            break;
        }
        const auto state = *found;
        const auto replaced =
            std::find_if(state->tracks_.begin(), state->tracks_.end(), [&](const Track &candidate) {
                return candidate.view_.lock().get() == &view && candidate.property_ == property;
            });
        if (!state->inProcess_ && replaced->additive_) {
            state->stop(false);
            continue;
        }
        if (!state->inProcess_) {
            // Core Animation replaces the animation of the same key alone: it stops without
            // kOCAAnimationFinished, and the block's other animations run on. The block completes when its
            // last animation stops, with that animation's flag.
            state->tracks_.erase(replaced);
            if (std::none_of(state->tracks_.begin(), state->tracks_.end(), [&](const Track &candidate) {
                    return candidate.view_.lock().get() == &view;
                })) {
                std::erase(view.propertyAnimations_, state);
            }
            if (state->tracks_.empty()) {
                state->complete(false);
            }
            continue;
        }
        // An in-process spring hands its state to the new in-process animation of the property; any
        // other change ends that spring alone, leaving the animation's other properties running.
        const auto track =
            std::find_if(state->tracks_.begin(), state->tracks_.end(), [&](const Track &candidate) {
                return candidate.view_.lock().get() == &view && candidate.property_ == property;
            });
        if (inProcessCapture) {
            running = std::move(track->springs_);
        }
        state->tracks_.erase(track);
        if (std::none_of(state->tracks_.begin(), state->tracks_.end(), [&](const Track &candidate) {
                return candidate.view_.lock().get() == &view;
            })) {
            std::erase(view.propertyAnimations_, state);
        }
        if (state->tracks_.empty()) {
            state->complete(true);
        }
    }
    // The innermost explicit scope owns overlapping properties. Preserve the
    // original displayed value when a nested scope takes over a parent's track.
    for (size_t i = 0; i < captureStack.size() && (disabled || i + 1 < captureStack.size()); ++i) {
        auto &tracks = captureStack[i]->tracks_;
        for (const auto &track : tracks) {
            if (track.view_.lock().get() == &view && track.property_ == property) {
                from = track.from_;
            }
        }
        std::erase_if(tracks, [&](const Track &track) {
            return track.view_.lock().get() == &view && track.property_ == property;
        });
    }
    if (captureStack.empty() || disabled) {
        return;
    }
    auto &tracks = captureStack.back()->tracks_;
    for (auto &track : tracks) {
        if (track.view_.lock().get() == &view && track.property_ == property) {
            track.to_ = std::move(to);
            return;
        }
    }
    tracks.push_back({view.shared_from_this(), property, std::move(from), std::move(to), std::move(running)});
    tracks.back().additive_ = additive;
}

void ViewAnimationState::withoutAnimation(const std::function<void()> &changes) {
    const bool previous = std::exchange(captureDisabled, true);
    try {
        if (changes) {
            changes();
        }
    } catch (...) {
        captureDisabled = previous;
        throw;
    }
    captureDisabled = previous;
}

bool ViewAnimationState::isCapturing() {
    return !captureDisabled && !captureStack.empty();
}

bool ViewAnimationState::areAnimationsEnabled() {
    return !captureDisabled;
}

double ViewAnimationState::currentAnimationDuration() {
    return isCapturing() ? captureStack.back()->duration_ : 0;
}

std::optional<AnimatedValue> ViewAnimationState::targetValue(const View &view, AnimatedProperty property) {
    // The newest running animation's target, or the model value of an additively animated property.
    if (const auto *model = additiveModel(view, property)) {
        return model->value;
    }
    std::optional<AnimatedValue> result;
    for (const auto &state : view.propertyAnimations_) {
        if (!state->running_) {
            continue;
        }
        for (const auto &track : state->tracks_) {
            if (track.property_ == property && track.view_.lock().get() == &view) {
                result = track.to_;
            }
        }
    }
    return result;
}

std::optional<ipr::Rect> ViewAnimationState::targetBounds(const View &view) {
    const auto target = targetValue(view, AnimatedProperty::Bounds);
    return target ? std::optional(std::get<ipr::Rect>(*target)) : std::nullopt;
}

AnimatedValue ViewAnimationState::resolved(const Track &track, const AnimatedValue &value) {
    const auto color = std::get_if<Color>(&value);
    const auto view = track.view_.lock();
    return color && view ? AnimatedValue(color->components(view->traitCollection())) : value;
}

void ViewAnimationState::apply(const Track &track, const AnimatedValue &value, bool updatesModel) {
    const auto view = track.view_.lock();
    if (!view) {
        return;
    }
    ValueApplication application;
    switch (track.property_) {
        case AnimatedProperty::Bounds:
            view->setBounds(std::get<ipr::Rect>(value));
            break;
        case AnimatedProperty::Center:
            view->setCenter(std::get<ipr::Point>(value));
            break;
        case AnimatedProperty::Alpha:
            view->setAlpha(std::clamp(std::get<double>(value), 0.0, 1.0));
            break;
        case AnimatedProperty::BackgroundColor:
            // Animation frames change the displayed fill; the view keeps the color it was given
            // unless an animation restores its previous color.
            if (const auto color = std::get_if<Color>(&value)) {
                if (updatesModel) {
                    view->backgroundColor_ = *color;
                }
                view->layer_->setBackgroundColor(color->components(view->traitCollection()));
            } else {
                view->layer_->setBackgroundColor(std::get<ipr::Color>(value));
            }
            break;
        case AnimatedProperty::Transform:
            view->setTransform(std::get<ipr::Transform3D>(value));
            break;
        case AnimatedProperty::Contents:
            view->layer_->setContent(std::get<std::shared_ptr<ipr::LayerContent>>(value));
            break;
    }
}

bool ViewAnimationState::affects(const View &view, AnimatedProperty property) const {
    return running_ && std::any_of(tracks_.begin(), tracks_.end(), [&](const Track &track) {
               return track.view_.lock().get() == &view && track.property_ == property;
           });
}

bool ViewAnimationState::isRunning() const {
    return running_;
}

void ViewAnimationState::advance(double timestamp) {
    if (!running_ || !std::isfinite(timestamp) || (lastTimestamp_ && timestamp <= *lastTimestamp_)) {
        return;
    }
    if (inProcess_) {
        advanceInProcess(timestamp);
        return;
    }
    lastTimestamp_ = timestamp;
    if (!start_) {
        start_ = timestamp;
    }
    const double elapsed = timestamp - *start_ - delay_;
    if (elapsed < 0) {
        return;
    }
    const double cycle = duration_ * (options_.autoreverses() ? 2 : 1);
    if (options_.repeatCount() != 0 && elapsed >= cycle * options_.repeatCount()) {
        stop(true);
        return;
    }
    double time = std::fmod(elapsed, cycle);
    if (options_.autoreverses() && time > duration_) {
        time = cycle - time;
    }
    const double progress = spring_ ? springProgress(*spring_, velocity_, time)
                                    : ViewAnimation::progress(options_.curve(), time / duration_);
    progress_ = progress;
    const auto tracks = tracks_;
    bool hasTarget = false;
    for (const auto &track : tracks) {
        if (!running_) {
            return;
        }
        if (!track.view_.expired()) {
            hasTarget = true;
            if (track.additive_) {
                applyAdditive(track);
            } else {
                apply(track, interpolate(resolved(track, track.from_), resolved(track, track.to_), progress));
            }
        }
    }
    if (!hasTarget) {
        complete(false);
    }
}

void ViewAnimationState::stop(bool finished) {
    if (!running_) {
        return;
    }
    const auto lifetime = shared_from_this();
    running_ = false;
    for (const auto &track : tracks_) {
        if (track.additive_) {
            // An ended additive animation's offset leaves the sum; a cancelled one leaves the property
            // where it is when no other additive animation of it runs.
            AnimatedValue displayed = track.to_;
            if (!finished) {
                if (const auto view = track.view_.lock()) {
                    switch (track.property_) {
                        case AnimatedProperty::Bounds:
                            displayed = view->bounds();
                            break;
                        case AnimatedProperty::Center:
                            displayed = view->center();
                            break;
                        default:
                            displayed = view->transform();
                            break;
                    }
                }
            }
            settleAdditive(track, displayed, finished);
        } else if (finished) {
            // The layer keeps the model value the setter gave it; once the animation is removed the
            // property shows it, an autoreversing animation's included.
            apply(track, track.to_);
        }
    }
    complete(finished);
}

void ViewAnimationState::complete(bool finished) {
    running_ = false;
    const auto lifetime = shared_from_this();
    for (const auto &track : tracks_) {
        if (const auto view = track.view_.lock()) {
            std::erase(view->propertyAnimations_, lifetime);
        }
    }
    tracks_.clear();
    auto completion = std::move(completion_);
    if (completion) {
        CaptureSuspension suspension;
        completion(finished);
    }
}
} // namespace detail
} // namespace uiui
