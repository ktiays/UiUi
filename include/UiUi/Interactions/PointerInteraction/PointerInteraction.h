//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Events/Touch.h"
#include "UiUi/Interactions/Interaction.h"
#include "UiUi/Interactions/PointerInteraction/PointerRegion.h"
#include "UiUi/Interactions/PointerInteraction/PointerStyle.h"
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace uiui {

class PointerInteraction;

namespace detail::pointerInteraction {
class HoverDriver;
struct PointerUpdate;
} // namespace detail::pointerInteraction

// UIPointerRegionRequest: where the pointer is, in the interaction's view's coordinates, and the modifier
// keys held.
struct PointerRegionRequest {
    ipr::Point location;
    KeyModifierFlags modifiers = KeyModifierFlags::None;
};

// UIPointerInteractionAnimator: animations and completions a delegate adds when the pointer enters or
// leaves a region. They run alongside the pointer's effect: with the content effect's springs for an
// effect style, else in a spring of damping ratio 1 and response 0.4.
class PointerInteractionAnimator {
    public:
    void addAnimations(std::function<void()> animations);

    void addCompletion(std::function<void(bool finished)> completion);

    // Each animation once, then the list is emptied.
    void performAllAnimations();

    // Each completion once, then the list is emptied.
    void performAllCompletions(bool finished);

    private:
    std::vector<std::function<void()>> animations_;
    std::vector<std::function<void(bool)>> completions_;
};

// UIPointerInteractionDelegate. The delegate is held weakly.
class PointerInteractionDelegate {
    public:
    virtual ~PointerInteractionDelegate() = default;

    // -pointerInteraction:regionForRequest:defaultRegion:: the region under the pointer, or null for none.
    // The default region covers the interaction's view; a delegate that does not provide regions answers it.
    virtual std::shared_ptr<PointerRegion> regionForRequest(
        PointerInteraction &interaction,
        const PointerRegionRequest &request,
        const std::shared_ptr<PointerRegion> &defaultRegion
    ) {
        return defaultRegion;
    }

    // -pointerInteraction:styleForRegion:: the region's style. nullopt is UIKit's nil: the system pointer
    // without an effect (a delegate that does not provide styles answers it).
    virtual std::optional<PointerStyle>
    styleForRegion(PointerInteraction &interaction, const std::shared_ptr<PointerRegion> &region) {
        return std::nullopt;
    }

    // -pointerInteraction:willEnterRegion:animator:.
    virtual void willEnterRegion(
        PointerInteraction &interaction,
        const std::shared_ptr<PointerRegion> &region,
        PointerInteractionAnimator &animator
    ) {}

    // -pointerInteraction:willExitRegion:animator:.
    virtual void willExitRegion(
        PointerInteraction &interaction,
        const std::shared_ptr<PointerRegion> &region,
        PointerInteractionAnimator &animator
    ) {}
};

// UIPointerInteraction: the pointer's effect over its view. Its driver attaches a hover gesture recognizer
// and a press gesture recognizer to the view; each hover or press update asks the delegate for the region
// under the pointer, and entering a region asks for its style, which the interaction applies: an effect
// style becomes a content effect on its preview's view (the platter that scales it, and the lens of the
// highlight effect), any other style goes to the window's pointer arbiter. Leaving the region ends the
// effect. Nested interactions do not stack: the innermost view's hover recognizer prevents its ancestors'.
// UIKit's interaction invalidates itself when a view controller is presented; UiUi has no such
// notification and does not build it. The asynchronous region delegate
// (_pointerInteraction:regionForRequest:defaultRegion:completion:), the pencil hover driver and the debug
// UI are not built.
class PointerInteraction : public Interaction {
    public:
    // Enabled, pausing pointer updates while panning, with the hover driver (the pencil hover driver needs
    // PencilAndPaper and is not built).
    explicit PointerInteraction(const std::shared_ptr<PointerInteractionDelegate> &delegate = nullptr);

    ~PointerInteraction() override;

    std::shared_ptr<PointerInteractionDelegate> delegate() const {
        return delegate_.lock();
    }

    bool isEnabled() const {
        return enabled_;
    }

    // A change updates whether the driver is attached.
    void setEnabled(bool enabled);

    void invalidate();

    const std::shared_ptr<PointerRegion> &currentRegion() const {
        return currentRegion_;
    }

    // YES from the initializer.
    bool pausesPointerUpdatesWhilePanning() const {
        return pausesPointerUpdatesWhilePanning_;
    }

    void setPausesPointerUpdatesWhilePanning(bool pauses) {
        pausesPointerUpdatesWhilePanning_ = pauses;
    }

    // A region of the view's bounds without an identifier, made on first use.
    const std::shared_ptr<PointerRegion> &defaultRegion();

    // The delegate's region at `point` (view coordinates), asked synchronously and without requiring the
    // hover location inside it.
    std::shared_ptr<PointerRegion> pointerRegionAtPoint(ipr::Point point, KeyModifierFlags modifiers);

    // Without a delegate, the automatic effect on the view when the view is in a window, else none; with
    // one, its style for the region.
    std::optional<PointerStyle> pointerStyleForRegion(const std::shared_ptr<PointerRegion> &region);

    // The hover driver's gesture recognizers, for inspection: the hover recognizer and the press recognizer.
    std::vector<std::shared_ptr<GestureRecognizer>> driverGestureRecognizers() const;

    void willMoveToView(const std::shared_ptr<View> &view) override;

    void didMoveToView(const std::shared_ptr<View> &view) override;

    protected:
    // Runs the drivers' pending invalidations, as UIKit runs them once the Core Animation transaction
    // commits.
    bool advanceAnimations(double timestamp) override;

    private:
    friend class detail::pointerInteraction::HoverDriver;

    // Enabled and with a view, the drivers attach to the view; otherwise they detach.
    void updateInteractionIsEnabled();

    void driverDidIssueUpdate(
        detail::pointerInteraction::HoverDriver &driver,
        const detail::pointerInteraction::PointerUpdate &update
    );

    // The hover recognizer pauses while panning as the interaction does.
    void driverWillAttachHoverGestureRecognizer(GestureRecognizer &recognizer);

    void driverDidExit();

    // The current region becomes null.
    void pointerDidExit();

    void updateCurrentRegionIfNecessary(
        const std::shared_ptr<PointerRegion> &region, const detail::pointerInteraction::PointerUpdate &update
    );

    void pointerDidEnterRegion(
        const std::shared_ptr<PointerRegion> &region, const detail::pointerInteraction::PointerUpdate &update
    );

    void pointerDidExitRegion(const std::shared_ptr<PointerRegion> &region, bool willEnterNewRegion);

    void runAlongsideAnimator(const std::shared_ptr<PointerInteractionAnimator> &animator);

    void modifiersDidChangeInRegion(
        const std::shared_ptr<PointerRegion> &region, const detail::pointerInteraction::PointerUpdate &update
    );

    std::shared_ptr<PointerInteractionAnimator>
    notifyDelegateWillEnterRegion(const std::shared_ptr<PointerRegion> &region);

    std::shared_ptr<PointerInteractionAnimator>
    notifyDelegateWillExitRegion(const std::shared_ptr<PointerRegion> &region);

    void updatePointerStyleForRegion(
        const std::shared_ptr<PointerRegion> &region,
        const detail::pointerInteraction::PointerUpdate &update,
        const std::shared_ptr<PointerInteractionAnimator> &animator
    );

    void applyPointerStyle(
        const std::optional<PointerStyle> &style,
        const std::shared_ptr<PointerRegion> &region,
        const std::shared_ptr<PointerInteractionAnimator> &animator
    );

    bool regionContainsCurrentHoverLocation(const std::shared_ptr<PointerRegion> &region) const;

    void queryDelegateForRegionWithRequest(
        const PointerRegionRequest &request,
        const std::function<void(const std::shared_ptr<PointerRegion> &)> &completion,
        bool forceSynchronous
    );

    std::weak_ptr<PointerInteractionDelegate> delegate_;
    bool hasDelegate_ = false;
    bool enabled_ = true;
    bool pausesPointerUpdatesWhilePanning_ = true;
    uint64_t generationID_ = 0;
    std::shared_ptr<PointerRegion> defaultRegion_;
    std::shared_ptr<PointerRegion> currentRegion_;
    std::shared_ptr<PointerRegion> mostRecentRegion_;
    KeyModifierFlags currentModifiers_ = KeyModifierFlags::None;
    std::vector<std::shared_ptr<detail::pointerInteraction::HoverDriver>> drivers_;
};

} // namespace uiui
