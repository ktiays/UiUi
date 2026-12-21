//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Interactions/PointerInteraction/PointerInteraction.h"
#include <functional>
#include <memory>
#include <vector>

namespace uiui::detail {
class PointerArbiter;
class PointerEffectPlatterView;

// The effect of an effect style on its preview's view while the pointer is in its region. Beginning
// installs a platter (PointerEffectPlatterView) over the view and springs its transform to the effect's
// scale; ending springs it back and removes the platter once every animation has finished. The style is
// committed to the arbiter when the effect becomes active and the region exited when it stops.
class PointerContentEffect : public std::enable_shared_from_this<PointerContentEffect> {
    public:
    // Inactive (0), active (1), or ending into a new region (2).
    enum class State { Inactive = 0, Active = 1, EndingIntoNewRegion = 2 };

    using Completion = std::function<void(PointerContentEffect &)>;

    // The style and region (_setStyle:andRegion:), and a lift progress property of value 1 whose changes
    // update the effect
    // (+_createTransformerWithInputAnimatableProperties:presentationValueChangedCallback:). UiUi's lift
    // progress property presents its value at once: the hosts report no touch force, so it stays 1 for a
    // pointer.
    PointerContentEffect(
        const PointerStyle &style,
        const std::shared_ptr<PointerRegion> &region,
        const std::shared_ptr<PointerArbiter> &arbiter
    );

    ~PointerContentEffect();

    const PointerStyle &style() const {
        return style_;
    }

    const std::shared_ptr<PointerRegion> &region() const {
        return region_;
    }

    State state() const {
        return state_;
    }

    const std::shared_ptr<PointerEffectPlatterView> &platterView() const {
        return platterView_;
    }

    double liftProgress() const {
        return liftProgress_;
    }

    ipr::Point hoverLocation() const {
        return hoverLocation_;
    }

    bool isPressed() const {
        return pressed_;
    }

    int animationCount() const {
        return animationCount_;
    }

    // The platter transform and tint view scale of the last update (the targets of the scale-up spring).
    const ipr::AffineTransform &platterTransform() const {
        return platterTransform_;
    }

    double tintViewScale() const {
        return tintViewScale_;
    }

    // The content slip of the last update: the plasma rubber band times the hover location's offset from the
    // region's center.
    ipr::Point slip() const {
        return slip_;
    }

    // A different style is kept and the platter takes it.
    void setStyle(const PointerStyle &style);

    // An active effect commits its style again.
    void setStyleAndRegion(const PointerStyle &style, const std::shared_ptr<PointerRegion> &region);

    void setDescriptorAndKey(const PointerStyle &descriptor, const std::shared_ptr<PointerRegion> &key) {
        setStyleAndRegion(descriptor, key);
    }

    void begin();

    // Ending into a new region, or inactive.
    void end(bool willEnterNewRegion);

    // A change presses the platter (in a 0.2 s animation when animated: only its tint view, not built,
    // changes) and updates the effect.
    void setPressed(bool pressed, bool animated);

    // A change sets the lift progress property in the effect's lift progress spring (damping ratio 1,
    // response 0.5; presented at once in UiUi).
    void setLiftProgress(double progress);

    // A change updates the effect. The location is in the region's reference view's coordinates.
    void setHoverLocation(ipr::Point location);

    void setEntranceAnimator(std::shared_ptr<PointerInteractionAnimator> animator) {
        entranceAnimator_ = std::move(animator);
    }

    void setExitAnimator(std::shared_ptr<PointerInteractionAnimator> animator) {
        exitAnimator_ = std::move(animator);
    }

    // Run with the effect once it ended and its animations finished.
    void addCompletion(Completion completion);

    private:
    // 0 while pressed, else the lift progress property's presented value.
    double currentAnimatedLiftProgress() const;

    void updateFromState(State from, State to);

    // The completion of the effect's springs: when the last animation ends, an active effect runs its
    // entrance animator's completions; otherwise the exit animator's, the platter is torn down and the
    // effect's completions run.
    void animationDidFinish();

    // Updates the lens alpha and tint and the platter shadow alpha and tint within the damped spring.
    void updateDampedValues(State to);

    // Updates the lens geometry for the effect.
    void updateLensGeometry(State to, ipr::Point slip);

    // Unless suppressed by pointer style options, the arbiter applies the style for the region.
    void commitPointerStyleToArbiter(const std::function<void()> &completion);

    void createAndInstallPlatterView();

    void tearDownPlatterView();

    // The ancestor of the preview's view (or the view) whose superview is the target container. The
    // preview's accessory views are not built.
    std::shared_ptr<View> positionReferenceViewForPreview(const TargetedPreview &preview) const;

    void
    anchorPlatterView(PointerEffectPlatterView &platter, const TargetedPreview &preview, bool updateBounds);

    // Updates the preview, tint shape (`TintTakesPointerShape`), tint mode (`TintOverlay` /
    // `TintUnderlay`), and soft shadow on the platter view for `style`.
    void updatePlatterViewForStyle(PointerEffectPlatterView *platter, const PointerStyle &style);

    PointerStyle style_;
    std::shared_ptr<PointerRegion> region_;
    std::weak_ptr<PointerArbiter> arbiter_;
    State state_ = State::Inactive;
    std::shared_ptr<PointerEffectPlatterView> platterView_;
    std::shared_ptr<PointerInteractionAnimator> entranceAnimator_;
    std::shared_ptr<PointerInteractionAnimator> exitAnimator_;
    std::vector<Completion> completions_;
    std::optional<ipr::Point> initialEffectPlatterPosition_;
    ipr::Point hoverLocation_;
    ipr::AffineTransform platterTransform_;
    ipr::Point slip_;
    double liftProgress_ = 0;
    double liftProgressProperty_ = 1;
    double tintViewScale_ = 1;
    int animationCount_ = 0;
    bool pressed_ = false;
};

} // namespace uiui::detail
