//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Source/AnimationKit/SpringAnimationState/SpringAnimationState.h"
#include "UiUi/Animation/ViewAnimation/ViewAnimation.h"
#include "UiUi/Animation/Spring.h"
#include "UiUi/Colors/Color.h"
#include <optional>
#include "Scene/Layer.h"
#include "Scene/LayerContent.h"
#include "Scene/Color.h"
#include <variant>
#include <vector>

namespace uiui::detail {
using AnimatedProperty = AnimatableProperty;
// Background colors are recorded as colors and resolved with the view's traits on each update.
// Contents are the layer's images; between them the layer shows their interpolation.
using AnimatedValue = std::variant<
    ipr::Rect,
    ipr::Point,
    double,
    ipr::Color,
    ipr::Transform3D,
    Color,
    std::shared_ptr<ipr::LayerContent>>;

class ViewAnimationState : public std::enable_shared_from_this<ViewAnimationState> {
    public:
    static std::shared_ptr<ViewAnimationState> capture(
        double duration,
        double delay,
        AnimationOptions options,
        std::optional<Spring> spring,
        double velocity,
        const std::function<void()> &animations,
        ViewAnimation::Completion completion
    );

    static std::shared_ptr<ViewAnimationState> captureInProcess(
        double dampingRatio,
        double response,
        const std::function<void()> &animations,
        ViewAnimation::Completion completion
    );

    static void record(View &view, AnimatedProperty property, AnimatedValue from, AnimatedValue to);

    // After a setter stores a value that record took as a change without animation, shows what the
    // property's running animation draws now: the new model plus the offsets of its running additive
    // animations, or the running animation's value on its way to the new model. UIKit gets this from
    // Core Animation, which evaluates the layer's animations against its model whenever it renders;
    // UiUi commits the value itself, so no frame shows the bare model.
    static void presentRunningAnimation(View &view, AnimatedProperty property);

    static void withoutAnimation(const std::function<void()> &changes);

    // Whether supported setters currently record animations, +[UIView
    // _isInAnimationBlockWithAnimationsEnabled].
    static bool isCapturing();

    static bool areAnimationsEnabled();

    static double currentAnimationDuration();

    // The value a running animation of the view's `property` ends at: the model value UIKit keeps
    // in the layer while the presentation animates. Empty without one.
    static std::optional<AnimatedValue> targetValue(const View &view, AnimatedProperty property);

    static std::optional<ipr::Rect> targetBounds(const View &view);

    void advance(double timestamp);

    void stop(bool finished);

    bool isRunning() const;

    bool affects(const View &view, AnimatedProperty property) const;

    private:
    struct Track {
        std::weak_ptr<View> view_;
        AnimatedProperty property_;
        AnimatedValue from_;
        AnimatedValue to_;
        // In process: one spring per component of the value (animatableData), presented values
        // composed back into the property each frame.
        std::vector<animationKit::SpringAnimationState> springs_;
        double epsilonSquared_ = 0;
        double transformEpsilonSquared_ = 0;
        // Animated additively: the property shows its model value plus, for every running additive
        // animation of it, (from − to) × (1 − progress).
        bool additive_ = false;
        // A change without animation made in the same block after the property was set: the model
        // value the additive animation's offset is added to.
        std::optional<AnimatedValue> model_;
    };

    static bool shouldAnimateAdditively(const View &view, AnimatedProperty property, const AnimatedValue &to);

    // Applies the model value of an additively animated property (the newest additive animation's
    // target) plus every running additive animation's remaining offset, this one's included while it
    // runs.
    void applyAdditive(const Track &track) const;

    // After an additive animation ends: the other running additive animations of the property show
    // their sum, or, when none is left, the property shows its model value if the animation finished
    // and `value` (what it shows) if it was cancelled.
    void settleAdditive(const Track &track, const AnimatedValue &value, bool finished) const;

    void advanceInProcess(double timestamp);

    void startInProcessTrack(Track &track, std::vector<animationKit::SpringAnimationState> running);

    static AnimatedValue resolved(const Track &track, const AnimatedValue &value);

    // Frames change what a view displays; `updatesModel` also restores the property a setter
    // stores separately, such as the background color.
    static void apply(const Track &track, const AnimatedValue &value, bool updatesModel = false);

    void complete(bool finished);

    std::vector<Track> tracks_;
    double duration_ = 0;
    double delay_ = 0;
    double velocity_ = 0;
    AnimationOptions options_;
    std::optional<Spring> spring_;
    std::optional<double> start_;
    std::optional<double> lastTimestamp_;
    ViewAnimation::Completion completion_;
    bool running_ = true;
    bool inProcess_ = false;
    // The progress the last frame applied (0 before the start).
    double progress_ = 0;
    double dampingRatio_ = 1;
    double response_ = 0;
};
} // namespace uiui::detail
