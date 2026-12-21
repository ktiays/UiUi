//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <functional>
#include <memory>

namespace uiui {
class View;

namespace detail {
class ViewAnimationState;
}

// The timing curve of a view animation. The first four are UIViewAnimationCurve's; Default is Core
// Animation's default media timing function, control points (.25,.1) and (.25, 1), which UIKit's private
// view animation curve 5 resolves to.
enum class AnimationCurve { EaseInOut, EaseIn, EaseOut, Linear, Default };

enum class AnimatableProperty { Bounds, Center, Alpha, BackgroundColor, Transform, Contents };

class AnimationOptions {
    public:
    // A scope inside another takes the enclosing scope's duration unless it overrides the inherited
    // duration, and its curve (or spring) unless it overrides the inherited curve, as
    // UIViewAnimationOptionOverrideInheritedDuration and...OverrideInheritedCurve.
    AnimationOptions(
        AnimationCurve curve = AnimationCurve::EaseInOut,
        unsigned repeatCount = 1,
        bool autoreverses = false,
        bool overridesInheritedDuration = false,
        bool overridesInheritedCurve = false,
        bool beginsFromCurrentState = false
    )
        : curve_(curve), repeatCount_(repeatCount), autoreverses_(autoreverses),
          overridesInheritedDuration_(overridesInheritedDuration),
          overridesInheritedCurve_(overridesInheritedCurve), beginsFromCurrentState_(beginsFromCurrentState) {
    }

    AnimationCurve curve() const {
        return curve_;
    }

    bool overridesInheritedDuration() const {
        return overridesInheritedDuration_;
    }

    bool overridesInheritedCurve() const {
        return overridesInheritedCurve_;
    }

    // Number of complete cycles; zero repeats indefinitely.
    unsigned repeatCount() const {
        return repeatCount_;
    }

    bool autoreverses() const {
        return autoreverses_;
    }

    // UIViewAnimationOptionBeginFromCurrentState: an animation of a key that is not animated additively
    // starts from the presented value instead of the model value.
    bool beginsFromCurrentState() const {
        return beginsFromCurrentState_;
    }

    private:
    AnimationCurve curve_;
    unsigned repeatCount_;
    bool autoreverses_;
    bool overridesInheritedDuration_;
    bool overridesInheritedCurve_;
    bool beginsFromCurrentState_;
};

// An explicit animation handle. Dropping the handle does not cancel playback.
// Like View, every operation belongs to the owning UI thread.
class ViewAnimation {
    public:
    using Completion = std::function<void(bool finished)>;

    ViewAnimation() = default;

    bool isRunning() const;

    // Freeze at the current value, reporting finished=false exactly once.
    void cancel() const;

    // Apply the terminal value (the start for autoreversing cycles).
    void finish() const;

    static double progress(AnimationCurve curve, double fraction);

    private:
    friend class View;
    friend ViewAnimation detail_animateInProcess(std::shared_ptr<detail::ViewAnimationState> state);
    explicit ViewAnimation(std::shared_ptr<detail::ViewAnimationState> state);
    std::weak_ptr<detail::ViewAnimationState> state_;
};
} // namespace uiui
