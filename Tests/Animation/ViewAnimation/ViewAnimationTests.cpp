//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/View/View.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include "Scene/InterpolatedContent.h"
#include "Source/Animation/ViewAnimation/InProcessAnimationHost.h"
#include "Source/Animation/ViewAnimation/Internal/ViewAnimationState.h"
#include "Source/AnimationKit/SpringAnimationState/SpringAnimationState.h"
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace {
using namespace uiui;

void require(bool value, const char *message) {
    if (!value) {
        throw std::runtime_error(message);
    }
}

void near(double value, double expected, const char *message, double tolerance = 1e-8) {
    if (!std::isfinite(value) || std::abs(value - expected) >= tolerance) {
        throw std::runtime_error(
            std::string(message) + ": actual=" + std::to_string(value) +
            ", expected=" + std::to_string(expected)
        );
    }
}

// The fill a view displays; during an animation it differs from backgroundColor().
ipr::Color displayedBackground(const View &view) {
    return view.layer()->backgroundColor();
}

void timing() {
    near(ViewAnimation::progress(AnimationCurve::Linear, 0.3), 0.3, "Linear timing");
    near(
        ViewAnimation::progress(AnimationCurve::EaseInOut, 0.25),
        0.129161931047319,
        "Ease in/out Bezier inversion"
    );
    near(ViewAnimation::progress(AnimationCurve::EaseIn, 0.5), 0.315356812572539, "Ease in Bezier inversion");
    near(
        ViewAnimation::progress(AnimationCurve::EaseOut, 0.5), 0.684643187427461, "Ease out Bezier inversion"
    );
    // Default cubic Bezier timing function with control points (0.25, 0.1) and (0.25, 1.0).
    near(ViewAnimation::progress(AnimationCurve::Default, 0.5), 0.802403387584857, "Default timing");
    near(ViewAnimation::progress(AnimationCurve::Default, 0.25), 0.408510591355396, "Default timing early");
    for (const auto curve :
         {AnimationCurve::Linear,
          AnimationCurve::EaseInOut,
          AnimationCurve::EaseIn,
          AnimationCurve::EaseOut,
          AnimationCurve::Default}) {
        near(ViewAnimation::progress(curve, 0), 0, "Exact start");
        near(ViewAnimation::progress(curve, 1), 1, "Exact end");
    }
}

void properties() {
    auto view = std::make_shared<View>();
    view->setFrame({0, 0, 100, 80});
    view->setBackgroundColor({1, 0, 0, 1});
    int completions = 0;
    const auto animation = View::animate(
        2,
        1,
        {AnimationCurve::Linear},
        [&] {
            view->setFrame({100, 40, 200, 120});
            view->setAlpha(0.25);
            view->setAlpha(0.5);
            view->setBackgroundColor({0, 0, 1, 1});
            near(view->alpha(), 0.5, "Reads within scope see target");
        },
        [&](bool finished) {
            require(finished, "Natural finish must succeed");
            ++completions;
            require(!view->hasPendingAnimations(), "Completion sees completed state");
        }
    );
    require(animation.isRunning() && view->hasPendingAnimations(), "Animation registered");
    near(view->alpha(), 1, "Capture restores initial value");
    view->updateAnimations(10);
    view->updateAnimations(10.5);
    near(view->alpha(), 1, "Delay preserves value");
    view->updateAnimations(12);
    near(view->alpha(), 0.75, "Repeated assignment preserves first start");
    near(view->bounds().size.width, 150, "Size interpolation");
    near(view->center().x, 125, "Frame decomposes into bounds and position");
    near(displayedBackground(*view).red, 0.5, "Color interpolation");
    require(view->backgroundColor() == Color(0, 0, 1, 1), "The view keeps the color it was given");
    view->updateAnimations(11);
    near(view->alpha(), 0.75, "Regressing timestamps ignored");
    view->updateAnimations(13);
    require(!animation.isRunning() && completions == 1, "Completion delivered exactly once");
    animation.finish();
    animation.cancel();
    require(completions == 1, "Repeated termination is inert");
    view->setAlpha(0.2);
    require(!view->hasPendingAnimations(), "Ordinary setter never starts animation");
}

void interruption() {
    // Center animates additively: a second animation runs beside the first from the model value (from − to
    // → 0), and the property shows the model plus every running animation's remaining offset.
    auto view = std::make_shared<View>();
    int firstCompletions = 0;
    bool firstFinished = false;
    auto first = View::animate(
        1,
        0,
        {AnimationCurve::Linear},
        [&] { view->setCenter({100, 0}); },
        [&](bool finished) {
            firstFinished = finished;
            ++firstCompletions;
        }
    );
    view->updateAnimations(0);
    view->updateAnimations(0.4);
    auto second = View::animate(1, 0, {AnimationCurve::Linear}, [&] { view->setCenter({200, 0}); });
    require(first.isRunning() && firstCompletions == 0, "An additive animation runs beside the first");
    near(view->center().x, 40, "The sum is continuous at the retarget");
    view->updateAnimations(0.4);
    view->updateAnimations(0.9);
    // 200 + (0 − 100)(1 − 0.9) + (100 − 200)(1 − 0.5).
    near(view->center().x, 140, "The additive sum");
    view->updateAnimations(1.0);
    require(!first.isRunning() && firstCompletions == 1 && firstFinished, "The first finishes on time");
    near(view->center().x, 160, "Only the second's offset remains (200 − 100 × 0.4)");
    // A direct assignment changes the model; the running additive offset stays on top of it.
    view->setCenter({17, 0});
    require(second.isRunning(), "A direct assignment keeps the additive animation");
    // The next rendered frame shows the offset even when no animation update runs before it.
    // 17 + (100 − 200)(1 − 0.6).
    near(view->center().x, -23, "The offset adds to the new model value at once");
    view->updateAnimations(1.2);
    // 17 + (100 − 200)(1 − 0.8).
    near(view->center().x, -3, "The offset adds to the new model value");
    near(
        std::get<ipr::Point>(*detail::ViewAnimationState::targetValue(*view, AnimatableProperty::Center)).x,
        17,
        "The model value is the assigned one"
    );
    view->updateAnimations(2);
    require(!second.isRunning(), "The additive animation ends on time");
    near(view->center().x, 17, "The property rests at the assigned value");
    auto independent = View::animate(1, [&] { view->setAlpha(0); });
    view->setCenter({20, 0});
    require(independent.isRunning(), "Unrelated property does not cancel");
    independent.cancel();

    // Alpha is not additive: a replacement cancels the running animation and starts from the model value,
    // or from the presented value with BeginFromCurrentState.
    for (const bool current : {false, true}) {
        auto faded = std::make_shared<View>();
        faded->setAlpha(1);
        int cancelled = 0;
        View::animate(
            1,
            0,
            {AnimationCurve::Linear},
            [&] { faded->setAlpha(0); },
            [&](bool finished) {
                require(!finished, "A replaced alpha animation is cancelled");
                ++cancelled;
            }
        );
        faded->updateAnimations(0);
        faded->updateAnimations(0.5);
        View::animate(1, 0, AnimationOptions(AnimationCurve::Linear, 1, false, false, false, current), [&] {
            faded->setAlpha(1);
        });
        require(cancelled == 1, "The alpha replacement cancels the first");
        near(faded->alpha(), current ? 0.5 : 0, "From the presented value only with BeginFromCurrentState");
        faded->updateAnimations(0.5);
        faded->updateAnimations(1.0);
        near(faded->alpha(), current ? 0.75 : 0.5, "The replacement interpolates from its start");
    }

    // A direct assignment of a property that is not additive leaves its animation running: UIKit's
    // animation has a fromValue alone, so Core Animation now interpolates from it to the new model value,
    // and the block finishes on time.
    {
        auto faded = std::make_shared<View>();
        faded->setAlpha(1);
        int completions = 0;
        bool finished = false;
        auto fade = View::animate(
            1,
            0,
            {AnimationCurve::Linear},
            [&] { faded->setAlpha(0); },
            [&](bool value) {
                finished = value;
                ++completions;
            }
        );
        faded->updateAnimations(0);
        faded->updateAnimations(0.4);
        near(faded->alpha(), 0.6, "The fade runs");
        faded->setAlpha(0.5);
        require(fade.isRunning() && completions == 0, "A direct assignment keeps the animation");
        // 1 + (0.5 − 1) × 0.4: the next frame shows the animation, not the bare model value.
        near(faded->alpha(), 0.8, "The animation heads for the assigned value at once");
        faded->updateAnimations(0.8);
        near(faded->alpha(), 0.6, "The animation keeps its progress toward the new value");
        faded->updateAnimations(1.0);
        require(!fade.isRunning() && completions == 1 && finished, "The animation finishes on time");
        near(faded->alpha(), 0.5, "The property rests at the assigned value");
    }

    // Replacing one property's animation leaves the block's other animations running; the block completes
    // when its last animation stops, with that one's flag.
    for (const bool replaceLast : {false, true}) {
        auto faded = std::make_shared<View>();
        auto tinted = std::make_shared<View>();
        faded->setAlpha(1);
        tinted->setAlpha(1);
        int completions = 0;
        bool finished = false;
        auto group = View::animate(
            1,
            0,
            {AnimationCurve::Linear},
            [&] {
                faded->setAlpha(0);
                tinted->setAlpha(0);
            },
            [&](bool value) {
                finished = value;
                ++completions;
            }
        );
        faded->updateAnimations(0);
        tinted->updateAnimations(0);
        faded->updateAnimations(0.5);
        tinted->updateAnimations(0.5);
        View::animate(1, 0, {AnimationCurve::Linear}, [&] { faded->setAlpha(1); });
        require(group.isRunning() && completions == 0, "The block's other animation runs on");
        near(tinted->alpha(), 0.5, "The other property is not frozen");
        if (replaceLast) {
            View::animate(1, 0, {AnimationCurve::Linear}, [&] { tinted->setAlpha(1); });
            require(!group.isRunning() && completions == 1 && !finished, "The last replacement ends it");
            continue;
        }
        tinted->updateAnimations(0.75);
        near(tinted->alpha(), 0.25, "The other property keeps animating");
        tinted->updateAnimations(1.0);
        require(!group.isRunning() && completions == 1 && finished, "The last animation's flag completes it");
    }
}

void repeatAndSpring() {
    auto view = std::make_shared<View>();
    auto repeat = View::animate(1, 0, {AnimationCurve::Linear, 2, true}, [&] { view->setCenter({100, 0}); });
    view->updateAnimations(0);
    view->updateAnimations(1.25);
    near(view->center().x, 75, "Autoreverse traverses same curve backwards");
    view->updateAnimations(2.25);
    near(view->center().x, 25, "Second cycle");
    view->updateAnimations(4);
    // The model value: UIKit's layer keeps the value set in the block once the animation ends.
    near(view->center().x, 100, "Autoreverse terminal value");
    require(!repeat.isRunning(), "Finite repetition terminates");
    view->setCenter({0, 0});
    auto infinite =
        View::animate(1, 0, {AnimationCurve::Linear, 0, false}, [&] { view->setCenter({100, 0}); });
    view->updateAnimations(0);
    view->updateAnimations(1000.5);
    near(view->center().x, 50, "Infinite repetition skips cycles analytically");
    infinite.cancel();
    view->setCenter({0, 0});
    auto spring = View::animateSpring(0.5, 0.5, 0, 0, {}, [&] { view->setCenter({100, 0}); });
    view->updateAnimations(0);
    view->updateAnimations(0.25);
    // Analytic unit response: zeta=0.5, omega0=4*pi.
    const double expected = 1 - std::exp(-std::numbers::pi / 2) *
                                    (std::cos(std::sqrt(3.0) * std::numbers::pi / 2) +
                                     std::sin(std::sqrt(3.0) * std::numbers::pi / 2) / std::sqrt(3.0));
    near(view->center().x, 100 * expected, "Physical spring response");
    require(view->center().x > 100, "Spring position preserves overshoot");
    spring.finish();
    near(view->center().x, 100, "Spring exact terminal value");
}

void transformsAndBacking() {
    auto view = std::make_shared<View>();
    view->setFrame({0, 0, 100, 100});
    ipr::Transform3D rotation;
    rotation.m11 = 0;
    rotation.m12 = 1;
    rotation.m21 = -1;
    rotation.m22 = 0;
    auto animation = View::animate(1, 0, {AnimationCurve::Linear}, [&] {
        view->setTransform(rotation);
        view->setAlpha(0);
    });
    view->updateAnimations(0);
    auto assertion = view->takeMultiLayerAssertion();
    view->updateAnimations(0.5);
    const auto &m = view->transform();
    near(m.m11, std::sqrt(0.5), "Rotation angle interpolation");
    near(m.m11 * m.m22 - m.m12 * m.m21, 1, "Rotation does not collapse scale");
    near(view->outermostLayer()->opacity(), 0.5, "Animation follows backing replacement");
    animation.finish();
    require(view->transform() == rotation, "Exact transform endpoint");
}

void nativeSpringReferences() {
    struct SpringCase {
        bool modern;
        double duration;
        double dampingOrBounce;
        double velocity;
        bool expectsOvershoot;
    };
    const std::array<SpringCase, 8> cases{{
        {false, 0.5, 1.0, 0.0, false},
        {false, 0.5, 0.6, 0.0, true},
        {false, 0.8, 0.8, 4.0, true},
        {false, 0.6, 1.0, -2.0, false},
        {true, 0.5, 0.0, 0.0, false},
        {true, 0.5, 0.3, 0.0, true},
        {true, 0.6, -0.3, 0.0, false},
        {true, 0.5, 0.2, 5.0, true},
    }};
    for (const auto &entry : cases) {
        auto view = std::make_shared<View>();
        const auto changes = [&] { view->setCenter({1, 0}); };
        auto animation = entry.modern ? View::animateSpring(
                                            entry.duration,
                                            entry.dampingOrBounce,
                                            entry.velocity,
                                            0,
                                            {},
                                            changes
                                        )
                                      : View::animate(
                                            entry.duration,
                                            0,
                                            entry.dampingOrBounce,
                                            entry.velocity,
                                            {},
                                            changes
                                        );
        view->updateAnimations(0);
        near(view->center().x, 0.0, "Spring starts at initial value");
        bool sawOvershoot = false;
        double settledTime = 0.0;
        for (int step = 1; step <= 400; ++step) {
            const double t = step * 0.01;
            view->updateAnimations(t);
            const double x = view->center().x;
            require(std::isfinite(x), "Spring value must stay finite");
            if (x > 1.001) {
                sawOvershoot = true;
            }
            if (!animation.isRunning()) {
                settledTime = t;
                break;
            }
        }
        require(!animation.isRunning() && settledTime > 0.0, "Spring must finish in finite time");
        near(view->center().x, 1.0, "Spring snaps to exact endpoint on completion");
        if (entry.expectsOvershoot) {
            require(sawOvershoot, "Underdamped or positive-impulse spring should overshoot target");
        } else if (entry.velocity <= 0.0) {
            require(!sawOvershoot, "Critically or overdamped spring without positive impulse should not overshoot");
        }
    }
}

class LayoutHost final : public View {
    public:
    std::shared_ptr<View> child_ = std::make_shared<View>();
    ipr::Rect childFrame_{0, 0, 20, 20};

    protected:
    void layoutSubviews() override {
        child_->setFrame(childFrame_);
    }
};

void layoutAndFrame() {
    auto host = std::make_shared<LayoutHost>();
    host->addSubview(host->child_);
    host->layoutIfNeeded();
    auto animation = View::animate(1, 0, {AnimationCurve::Linear}, [&] {
        host->childFrame_ = {100, 40, 60, 40};
        host->setNeedsLayout();
        host->layoutIfNeeded();
    });
    host->updateAnimations(0);
    host->updateAnimations(0.5);
    near(host->child_->center().x, 70, "Layout callback changes are animated");
    near(host->child_->bounds().size.width, 40, "Layout bounds interpolation");
    animation.finish();
    auto view = std::make_shared<View>();
    view->setBounds({3, 4, 50, 60});
    auto assertion = view->takeMultiLayerAssertion();
    view->outermostLayer()->setAnchorPoint({0.25, 0.75});
    view->setFrame({20, 30, 80, 100});
    require(view->bounds().origin == ipr::Point{3, 4}, "Frame preserves multilayer client bounds origin");
    near(view->center().x, 40, "Frame preserves IPR anchor semantics");
    auto frame = View::animate(1, 0, {AnimationCurve::Linear}, [&] { view->setFrame({80, 60, 120, 140}); });
    view->updateAnimations(0);
    view->updateAnimations(0.5);
    require(view->bounds().origin == ipr::Point{3, 4}, "Animation preserves multilayer bounds origin");
    near(view->center().x, 75, "Animated frame preserves anchor semantics");
    frame.finish();
}

void nestedScopesAndDestruction() {
    auto a = std::make_shared<View>();
    auto b = std::make_shared<View>();
    ViewAnimation inner;
    auto outer = View::animate(1, [&] {
        a->setAlpha(0);
        inner = View::animate(2, [&] { a->setAlpha(0.5); });
        b->setAlpha(0);
        View::performWithoutAnimation([&] { b->setAlpha(0.25); });
    });
    // The outer block keeps b's animation: the change without animation is its new destination.
    require(outer.isRunning() && inner.isRunning(), "Nested scope owns overlapping property");
    near(a->alpha(), 1, "Nested takeover preserves displayed start");
    near(b->alpha(), 1, "The outer block's animation of b starts from its displayed value");
    near(
        std::get<double>(*detail::ViewAnimationState::targetValue(*b, AnimatableProperty::Alpha)),
        0.25,
        "A change without animation inside a block becomes that animation's destination"
    );
    outer.finish();
    near(b->alpha(), 0.25, "b ends at the value set without animation");
    inner.finish();
    near(a->alpha(), 0.5, "Nested endpoint");
    int interrupted = 0;
    auto group = View::animate(
        1,
        [&] {
            a->setAlpha(0);
            b->setAlpha(0);
        },
        [&](bool finished) {
            require(!finished, "Target destruction interrupts the group");
            ++interrupted;
        }
    );
    a.reset();
    require(!group.isRunning() && interrupted == 1, "Destruction completes once without retaining targets");
    b->updateAnimations(0);
    near(b->alpha(), 0.25, "Remaining target freezes after group cancellation");

    ViewAnimation replacement;
    auto first = View::animate(
        1,
        [&] { b->setAlpha(0); },
        [&](bool finished) {
            require(!finished, "Expected cancellation");
            replacement = View::animate(1, [&] { b->setAlpha(0.8); });
        }
    );
    auto last = View::animate(1, [&] { b->setAlpha(1); });
    require(
        !first.isRunning() && !replacement.isRunning() && last.isRunning(),
        "Reentrant replacement has one property owner"
    );
    last.finish();
    near(b->alpha(), 1, "Last writer wins after reentrant cancellation");
}

void scopesAndLifetime() {
    auto root = std::make_shared<View>();
    auto a = std::make_shared<View>();
    auto b = std::make_shared<View>();
    root->addSubview(a);
    root->addSubview(b);
    int completions = 0;
    auto group = View::animate(
        1,
        0,
        {AnimationCurve::Linear},
        [&] {
            a->setAlpha(0);
            b->setAlpha(0);
        },
        [&](bool finished) {
            require(finished, "Group natural completion");
            near(a->alpha(), 0, "First target complete before callback");
            near(b->alpha(), 0, "Second target complete before callback");
            ++completions;
            View::animate(1, [&] { a->setAlpha(1); });
        }
    );
    root->updateAnimations(0);
    root->updateAnimations(1);
    require(
        completions == 1 && !group.isRunning() && root->hasPendingAnimations(),
        "Reentrant completion starts new animation"
    );
    root->updateAnimations(2);
    root->updateAnimations(3);
    auto nested = View::animate(2, [&] {
        a->setAlpha(0);
        View::animate(1, [&] { b->setAlpha(1); });
    });
    nested.cancel();
    root->updateAnimations(4);
    root->updateAnimations(5);
    bool threw = false;
    try {
        View::animate(1, [&] {
            a->setAlpha(0.1);
            throw std::runtime_error("test");
        });
    } catch (const std::runtime_error &) {
        threw = true;
    }
    require(threw, "Capture exception propagates");
    near(a->alpha(), 1, "Failed scope restores values");
    View::performWithoutAnimation([&] { a->setAlpha(0.7); });
    near(a->alpha(), 0.7, "Immediate changes");
    auto detached = std::make_shared<View>();
    auto lifetime = View::animate(1, [&] { detached->setAlpha(0); });
    std::weak_ptr<View> weak = detached;
    detached.reset();
    require(weak.expired() && !lifetime.isRunning(), "Animation tracks do not retain targets");
    int zero = 0;
    auto instant = View::animate(0, [&] { a->setAlpha(0.3); }, [&](bool finished) { zero += finished; });
    near(a->alpha(), 0.3, "Zero duration applies immediately");
    require(zero == 1 && !instant.isRunning(), "Zero duration completes synchronously");
    bool rejected = false;
    try {
        View::animate(std::numeric_limits<double>::quiet_NaN(), [] {});
    } catch (const std::invalid_argument &) {
        rejected = true;
    }
    require(rejected, "Invalid duration rejected");
}

// A nested scope takes the enclosing scope's duration and curve unless its options override them.
void nestedScopesInheritDurationAndCurve() {
    auto a = std::make_shared<View>();
    auto b = std::make_shared<View>();
    ViewAnimation inherited;
    ViewAnimation overriding;
    View::animate(0.2, 0, AnimationOptions(AnimationCurve::Linear), [&] {
        inherited = View::animate(0.47, 0, AnimationOptions(AnimationCurve::EaseIn), [&] { a->setAlpha(0); });
        overriding =
            View::animate(0.47, 0, AnimationOptions(AnimationCurve::EaseIn, 1, false, true, true), [&] {
                b->setAlpha(0);
            });
    });
    a->updateAnimations(10);
    b->updateAnimations(10);
    a->updateAnimations(10.1);
    b->updateAnimations(10.1);
    near(a->alpha(), 0.5, "A nested scope inherits the enclosing duration and curve");
    near(
        b->alpha(),
        1 - ViewAnimation::progress(AnimationCurve::EaseIn, 0.1 / 0.47),
        "Overrides keep the scope's own"
    );
    a->updateAnimations(10.25);
    require(!inherited.isRunning() && a->alpha() == 0, "The inherited duration ends the nested animation");
    require(overriding.isRunning(), "The overriding duration keeps the nested animation running");
    overriding.finish();
}

// A solid premultiplied BGRA image.
class SolidImage final : public ipr::ImageSource {
    public:
    SolidImage(double width, uint8_t value) : width_(width), value_(value) {}

    ipr::Size pixelSize() const override {
        return {width_, 4};
    }

    bool rasterize(size_t width, size_t height, ipr::Size, std::vector<uint8_t> &pixels) const override {
        pixels.assign(width * height * 4, value_);
        return true;
    }

    private:
    double width_;
    uint8_t value_;
};

// A view that animates its contents, as UISegmentLabel does.
class CrossfadingView final : public View {
    public:
    using View::setLayerContents;

    protected:
    bool shouldAnimateProperty(AnimatableProperty property) const override {
        return property == AnimatableProperty::Contents || View::shouldAnimateProperty(property);
    }
};

class PlainView final : public View {
    public:
    using View::setLayerContents;
};

double interpolationFraction(const View &view) {
    const auto image = std::dynamic_pointer_cast<ipr::ImageContent>(view.layer()->content());
    const auto mix =
        image ? std::dynamic_pointer_cast<const ipr::InterpolatedImageSource>(image->source()) : nullptr;
    return mix ? mix->fraction() : -1;
}

// Contents change inside a scope crossfade only for a view that animates them; the layer shows the
// images' interpolation at the scope's timing, and an interrupting change starts from the image the
// running crossfade was heading to.
void contentsCrossfade() {
    const auto first = std::make_shared<ipr::ImageContent>(std::make_shared<SolidImage>(10, 0));
    const auto second = std::make_shared<ipr::ImageContent>(std::make_shared<SolidImage>(12, 200));
    const auto third = std::make_shared<ipr::ImageContent>(std::make_shared<SolidImage>(12, 100));
    auto plain = std::make_shared<PlainView>();
    plain->setLayerContents(first);
    View::animate(0.2, 0, AnimationOptions(AnimationCurve::Default), [&] {
        plain->setLayerContents(second);
    });
    require(
        plain->layer()->content() == second, "A view that does not animate its contents changes them at once"
    );

    auto view = std::make_shared<CrossfadingView>();
    view->setLayerContents(first);
    const auto animation = View::animate(0.2, 0, AnimationOptions(AnimationCurve::Default), [&] {
        view->setLayerContents(second);
    });
    require(
        view->layer()->content() == first && animation.isRunning(),
        "The crossfade starts from the displayed image"
    );
    view->updateAnimations(1);
    view->updateAnimations(1.1);
    near(
        interpolationFraction(*view),
        ViewAnimation::progress(AnimationCurve::Default, 0.5),
        "Crossfade fraction",
        1e-12
    );
    require(
        ipr::interpolationDestination(view->layer()->content()) == second,
        "The crossfade heads to the new image"
    );
    View::animate(0.2, 0, AnimationOptions(AnimationCurve::Default), [&] { view->setLayerContents(third); });
    require(!animation.isRunning(), "A new contents change takes over the running crossfade");
    view->updateAnimations(1.15);
    view->updateAnimations(1.25);
    const auto image = std::dynamic_pointer_cast<ipr::ImageContent>(view->layer()->content());
    const auto mix =
        image ? std::dynamic_pointer_cast<const ipr::InterpolatedImageSource>(image->source()) : nullptr;
    require(
        mix && mix->from() == second->source() && mix->to() == third->source(),
        "The interrupting crossfade starts from the image the first was heading to"
    );
    view->updateAnimations(1.4);
    require(view->layer()->content() == third, "The crossfade ends on the new image");
}

// Animations begin at the host's clock when the scope ends, as Core Animation begins them when the
// transaction commits, rather than at the next display update.
void animationsBeginWhenCommitted() {
    auto scene = std::make_shared<WindowScene>();
    double clock = 5;
    scene->setMediaTimeSource([&clock] { return clock; });
    scene->setBounds({0, 0, 200, 200});
    auto window = std::make_shared<Window>();
    window->setFrame({0, 0, 200, 200});
    scene->addWindow(window);
    window->makeKeyAndVisible();
    auto view = std::make_shared<View>();
    window->addSubview(view);
    scene->update(5);
    clock = 5.01;
    View::animate(0.2, 0, AnimationOptions(AnimationCurve::Linear), [&] { view->setAlpha(0); });
    clock = 5.02;
    scene->update(UpdateInfo{5.02, 5.03});
    near(view->alpha(), 1 - 0.02 / 0.2, "The animation runs from the commit, not the next update", 1e-9);
}
} // namespace

void inProcessSpringsRetarget() {
    using detail::animationKit::SpringAnimationState;
    auto view = std::make_shared<View>();
    view->setAlpha(0);
    int firstCompletions = 0;
    bool firstFinished = false;
    detail::animateUsingSpringBehavior(
        {1.0, 0.2},
        false,
        [&] {
            view->setAlpha(1);
            view->setCenter({100, 0});
        },
        [&](bool finished) {
            ++firstCompletions;
            firstFinished = finished;
        }
    );
    SpringAnimationState alpha(0);
    alpha.setTarget(1, 1.0, 0.2);
    SpringAnimationState x(0);
    x.setTarget(100, 1.0, 0.2);
    view->updateAnimations(0);
    view->updateAnimations(0.05);
    alpha.advance(0.05, 0.01 * 0.01);
    x.advance(0.05, 1);
    near(view->alpha(), alpha.presented(), "An in-process spring follows AnimationKit's closed form", 1e-9);
    near(view->center().x, x.presented(), "Each property springs on its own", 1e-9);
    // Retarget alpha alone on another behavior: value and velocity carry over.
    detail::animateUsingSpringBehavior({0.8, 0.3}, false, [&] { view->setAlpha(0); });
    alpha.setTarget(0, 0.8, 0.3);
    view->updateAnimations(0.05);
    view->updateAnimations(0.1);
    alpha.advance(0.05, 0.01 * 0.01);
    x.advance(0.05, 1);
    near(
        view->alpha(), std::clamp(alpha.presented(), 0.0, 1.0), "The retarget keeps value and velocity", 1e-9
    );
    near(view->center().x, x.presented(), "The first animation's other property keeps springing", 1e-9);
    require(firstCompletions == 0, "The first animation completes when its remaining property settles");
    for (double time = 0.1; time < 3; time += 1.0 / 60) {
        view->updateAnimations(time);
    }
    require(firstCompletions == 1 && firstFinished, "The first animation finishes");
    near(view->alpha(), 0, "The retargeted spring settles at its model value");
    near(view->center().x, 100, "The center settles at its model value");
    // Settled springs leave the view, whose host may then pause its display updates.
    require(!view->hasPendingAnimations(), "Settled in-process springs kept the view's animations pending");
    // A change outside an in-process animation ends that property's spring alone.
    detail::animateUsingSpringBehavior({1.0, 0.2}, false, [&] {
        view->setAlpha(1);
        view->setCenter({0, 0});
    });
    view->updateAnimations(3);
    view->updateAnimations(3.05);
    view->setAlpha(0.3);
    view->updateAnimations(3.1);
    near(view->alpha(), 0.3, "A direct assignment ends the alpha spring");
    require(view->center().x < 100 && view->center().x > 0, "The center keeps springing");
}

// Bounds and affine transforms are additive too; a running repeating animation of the key keeps a new one
// from being additive.
void additiveKeys() {
    auto view = std::make_shared<View>();
    view->setBounds({0, 0, 100, 100});
    View::animate(1, 0, {AnimationCurve::Linear}, [&] { view->setBounds({0, 0, 200, 100}); });
    view->updateAnimations(0);
    view->updateAnimations(0.5);
    View::animate(1, 0, {AnimationCurve::Linear}, [&] { view->setBounds({0, 0, 100, 100}); });
    near(view->bounds().size.width, 150, "Bounds stay continuous at the retarget");
    view->updateAnimations(0.5);
    view->updateAnimations(0.75);
    // 100 + (100 − 200)(1 − 0.75) + (200 − 100)(1 − 0.25).
    near(view->bounds().size.width, 150, "Bounds sum their offsets");

    const auto scaled = ipr::Transform3D::scale(2, 2);
    auto spinning = std::make_shared<View>();
    View::animate(1, 0, {AnimationCurve::Linear}, [&] { spinning->setTransform(scaled); });
    spinning->updateAnimations(0);
    spinning->updateAnimations(0.5);
    View::animate(1, 0, {AnimationCurve::Linear}, [&] { spinning->setTransform(ipr::Transform3D{}); });
    near(spinning->transform().m11, 1.5, "An affine transform animates additively");

    auto repeating = std::make_shared<View>();
    auto loop =
        View::animate(1, 0, {AnimationCurve::Linear, 0, false}, [&] { repeating->setCenter({100, 0}); });
    repeating->updateAnimations(0);
    repeating->updateAnimations(0.5);
    View::animate(1, 0, {AnimationCurve::Linear}, [&] { repeating->setCenter({0, 0}); });
    require(!loop.isRunning(), "A repeating animation of the key is replaced, not added to");
}

// The model of an additively animated property is taken when a block commits an animation: a block
// without duration, or one that throws, leaves no model behind for a later animation to start from.
void additiveModelFollowsCommittedBlocks() {
    auto view = std::make_shared<View>();
    view->setCenter({0, 0});
    View::animate(0, [&] { view->setCenter({50, 0}); });
    view->setCenter({70, 0});
    View::animate(0.3, 0, {AnimationCurve::Linear}, [&] { view->setCenter({100, 0}); });
    view->updateAnimations(0);
    near(view->center().x, 70, "A zero-duration block leaves no stale model");
    view->updateAnimations(0.15);
    near(view->center().x, 85, "The animation runs from the last value set");
    view->updateAnimations(1);
    near(view->center().x, 100, "The animation ends at its target");

    try {
        View::animate(1, [&] {
            view->setCenter({200, 0});
            throw std::runtime_error("thrown");
        });
    } catch (const std::runtime_error &) {
    }
    near(view->center().x, 100, "A throwing block restores the property");
    View::animate(0.3, 0, {AnimationCurve::Linear}, [&] { view->setCenter({130, 0}); });
    view->updateAnimations(1);
    near(view->center().x, 100, "A throwing block leaves no stale model");
    view->updateAnimations(1.15);
    near(view->center().x, 115, "The next animation runs from the restored value");
    view->updateAnimations(2);

    // While a block that set the property runs, a change without animation sets the model and leaves the
    // block's additive animation in place: the property ends at the later value and shows the model plus
    // the offsets.
    auto moved = std::make_shared<View>();
    moved->setCenter({0, 0});
    View::animate(1, 0, {AnimationCurve::Linear}, [&] { moved->setCenter({100, 0}); });
    moved->updateAnimations(0);
    moved->updateAnimations(0.5);
    auto inner = View::animate(1, 0, {AnimationCurve::Linear}, [&] {
        moved->setCenter({200, 0});
        View::performWithoutAnimation([&] { moved->setCenter({150, 0}); });
    });
    require(inner.isRunning(), "The block's additive animation stays");
    // 150 + (0 − 100)(1 − 0.5) + (100 − 200)(1 − 0).
    near(moved->center().x, 0, "The model plus both offsets");
    near(
        std::get<ipr::Point>(*detail::ViewAnimationState::targetValue(*moved, AnimatableProperty::Center)).x,
        150,
        "The model is the value set without animation"
    );
    moved->updateAnimations(0.5);
    moved->updateAnimations(2);
    near(moved->center().x, 150, "The property ends at the value set without animation");
}

int main() {
    try {
        timing();
        properties();
        inProcessSpringsRetarget();
        interruption();
        additiveKeys();
        additiveModelFollowsCommittedBlocks();
        repeatAndSpring();
        transformsAndBacking();
        scopesAndLifetime();
        nativeSpringReferences();
        nestedScopesAndDestruction();
        layoutAndFrame();
        nestedScopesInheritDurationAndCurve();
        contentsCrossfade();
        animationsBeginWhenCommitted();
        std::cout << "UiUi view animation tests passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
