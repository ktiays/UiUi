//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Interactions/PointerInteraction/PointerInteraction.h"
#include "UiUi/Gestures/HoverGestureRecognizer/HoverGestureRecognizer.h"
#include "UiUi/Gestures/LongPressGestureRecognizer/LongPressGestureRecognizer.h"
#include "Source/Animation/ViewAnimation/InProcessAnimationHost.h"
#include "Source/Interactions/PointerInteraction/Internal/PointerArbiter/PointerArbiter.h"
#include "Source/Interactions/PointerInteraction/Internal/PointerContentEffect/PointerContentEffect.h"
#include "Source/Interactions/PointerInteraction/Internal/PointerGeometry.h"
#include "Source/Interactions/PointerInteraction/Internal/PointerInteractionHoverDriver/PointerInteractionHoverDriver.h"
#include <cmath>

namespace uiui {

using detail::PointerArbiter;
using detail::PointerContentEffect;
using detail::pointerInteraction::HoverDriver;
using detail::pointerInteraction::PointerUpdate;

void PointerInteractionAnimator::addAnimations(std::function<void()> animations) {
    if (animations) {
        animations_.push_back(std::move(animations));
    }
}

void PointerInteractionAnimator::addCompletion(std::function<void(bool finished)> completion) {
    if (completion) {
        completions_.push_back(std::move(completion));
    }
}

void PointerInteractionAnimator::performAllAnimations() {
    const auto animations = std::move(animations_);
    animations_.clear();
    for (const auto &animation : animations) {
        animation();
    }
}

void PointerInteractionAnimator::performAllCompletions(bool finished) {
    const auto completions = std::move(completions_);
    completions_.clear();
    for (const auto &completion : completions) {
        completion(finished);
    }
}

PointerInteraction::PointerInteraction(const std::shared_ptr<PointerInteractionDelegate> &delegate)
    : delegate_(delegate), hasDelegate_(delegate != nullptr) {
    drivers_.push_back(std::make_shared<HoverDriver>(*this));
}

PointerInteraction::~PointerInteraction() {
    for (const auto &driver : drivers_) {
        driver->setView(nullptr);
        driver->detachSink();
    }
}

void PointerInteraction::setEnabled(bool enabled) {
    if (enabled_ == enabled) {
        return;
    }
    enabled_ = enabled;
    updateInteractionIsEnabled();
}

void PointerInteraction::invalidate() {
    if (!defaultRegion_) {
        return;
    }
    defaultRegion_.reset();
    ++generationID_;
    for (const auto &driver : drivers_) {
        driver->invalidate();
    }
    // The drivers update again once the Core Animation transaction commits: at the next animation update.
    setNeedsAnimationUpdate();
}

bool PointerInteraction::advanceAnimations(double) {
    const auto lifetime = shared_from_this();
    const auto drivers = drivers_;
    for (const auto &driver : drivers) {
        driver->performPendingInvalidation();
    }
    return false;
}

void PointerInteraction::willMoveToView(const std::shared_ptr<View> &) {
    for (const auto &driver : drivers_) {
        driver->setView(nullptr);
    }
}

void PointerInteraction::didMoveToView(const std::shared_ptr<View> &) {
    updateInteractionIsEnabled();
}

void PointerInteraction::updateInteractionIsEnabled() {
    const auto view = this->view();
    for (const auto &driver : drivers_) {
        driver->setView(enabled_ && view ? view : nullptr);
    }
}

std::vector<std::shared_ptr<GestureRecognizer>> PointerInteraction::driverGestureRecognizers() const {
    std::vector<std::shared_ptr<GestureRecognizer>> recognizers;
    for (const auto &driver : drivers_) {
        if (driver->hoverGestureRecognizer()) {
            recognizers.push_back(driver->hoverGestureRecognizer());
        }
        if (driver->pressGestureRecognizer()) {
            recognizers.push_back(driver->pressGestureRecognizer());
        }
    }
    return recognizers;
}

const std::shared_ptr<PointerRegion> &PointerInteraction::defaultRegion() {
    if (!defaultRegion_) {
        const auto view = this->view();
        defaultRegion_ = PointerRegion::regionWithRect(view ? view->bounds() : ipr::Rect{});
    }
    return defaultRegion_;
}

void PointerInteraction::driverDidIssueUpdate(HoverDriver &driver, const PointerUpdate &update) {
    const auto lifetime = shared_from_this();
    const auto interactionView = view();
    if (!interactionView) {
        return;
    }
    PointerRegionRequest request;
    request.location = update.location;
    request.modifiers = update.modifiers;
    const bool primaryPressed = (update.buttonMask & EventButtonMask::Primary) != EventButtonMask::None;
    const bool allowsWhilePressed = driver.allowsUpdatesWhilePrimaryButtonIsPressed();
    queryDelegateForRegionWithRequest(
        request,
        [&](const std::shared_ptr<PointerRegion> &region) {
            // While the primary button is down, the region changes only from a region that does not latch
            // to one that does, or back to the most recent region.
            const bool currentLatches = currentRegion_ && currentRegion_->isLatching();
            const bool latches = region && region->isLatching();
            const bool returns = region && mostRecentRegion_ && region->isEqual(*mostRecentRegion_);
            if (allowsWhilePressed || !primaryPressed || (!currentLatches && (latches || returns))) {
                updateCurrentRegionIfNecessary(region, update);
            }
        },
        false
    );
    const auto current = currentRegion_;
    const auto arbiter = PointerArbiter::arbiterForView(*interactionView);
    if (current && (!primaryPressed || !current->isLatching())) {
        if (regionContainsCurrentHoverLocation(current)) {
            if (arbiter) {
                if (const auto effect =
                        arbiter->contentEffectManager().objectForKeyedSubscript(currentRegion_)) {
                    effect->setPressed(update.buttonMask != EventButtonMask::None, true);
                }
            }
        } else {
            // "auto exiting region".
            pointerDidExit();
        }
    }
    const auto effect =
        arbiter ? arbiter->contentEffectManager().objectForKeyedSubscript(currentRegion_) : nullptr;
    if (!effect) {
        return;
    }
    if (update.maximumAltitude > update.z) {
        // A pencil's altitude lifts the effect from 60 % of the maximum altitude.
        effect->setLiftProgress(
            1 - std::max(std::min((update.z / update.maximumAltitude - 0.6) / 0.4, 1.0), 0.0)
        );
    } else if (effect->style().pointerEffect()) {
        // The touch force, rubber-banded towards ±2.5.
        double force = update.force;
        if (force != 0) {
            const double limit = force > 0 ? 2.5 : -2.5;
            force = (1 - 1 / (force / limit * 0.55 + 1)) * limit;
        }
        effect->setLiftProgress(1 - force);
    }
    if (!current) {
        return;
    }
    if (update.trackpadFingerDownCount != 0 || update.z > 0) {
        // The location goes through the screen's coordinate space into the region's reference view.
        const auto reference = current->referenceView();
        const auto location =
            reference ? detail::pointerInteraction::convertPoint(*interactionView, update.location, reference)
                      : std::nullopt;
        if (location) {
            effect->setHoverLocation(*location);
        }
    } else {
        effect->setHoverLocation(detail::pointerInteraction::rectCenter(current->rect()));
    }
}

void PointerInteraction::driverWillAttachHoverGestureRecognizer(GestureRecognizer &recognizer) {
    if (auto *hover = dynamic_cast<HoverGestureRecognizer *>(&recognizer)) {
        hover->setPausesWhilePanning(pausesPointerUpdatesWhilePanning_);
    }
}

void PointerInteraction::driverDidExit() {
    pointerDidExit();
}

void PointerInteraction::pointerDidExit() {
    updateCurrentRegionIfNecessary(nullptr, PointerUpdate{});
}

void PointerInteraction::updateCurrentRegionIfNecessary(
    const std::shared_ptr<PointerRegion> &region, const PointerUpdate &update
) {
    const auto lifetime = shared_from_this();
    const auto previous = currentRegion_;
    const auto previousModifiers = currentModifiers_;
    const bool sameRegion = pointerRegionsEqual(region, previous);
    const bool sameModifiers = update.modifiers == previousModifiers;
    if (sameRegion && sameModifiers) {
        return;
    }
    if (previous && !sameRegion) {
        pointerDidExitRegion(previous, region != nullptr);
    }
    currentRegion_ = region;
    currentModifiers_ = update.modifiers;
    if (const auto current = currentRegion_) {
        if (sameRegion) {
            modifiersDidChangeInRegion(current, update);
        } else {
            pointerDidEnterRegion(current, update);
        }
        mostRecentRegion_ = current;
    }
}

void PointerInteraction::pointerDidEnterRegion(
    const std::shared_ptr<PointerRegion> &region, const PointerUpdate &update
) {
    const auto animator = notifyDelegateWillEnterRegion(region);
    updatePointerStyleForRegion(region, update, animator);
    // The presentation notification observer (_handlePresentationNotification:) is not built.
}

void PointerInteraction::pointerDidExitRegion(
    const std::shared_ptr<PointerRegion> &region, bool willEnterNewRegion
) {
    const auto animator = notifyDelegateWillExitRegion(region);
    const auto view = this->view();
    const auto arbiter = view ? PointerArbiter::arbiterForView(*view) : nullptr;
    const auto effect =
        arbiter ? arbiter->contentEffectManager().objectForKeyedSubscript(currentRegion_) : nullptr;
    if (effect) {
        effect->setExitAnimator(animator);
        effect->end(willEnterNewRegion);
    } else {
        runAlongsideAnimator(animator);
        if (arbiter) {
            arbiter->exitRegion(region, !willEnterNewRegion);
        }
    }
}

void PointerInteraction::runAlongsideAnimator(const std::shared_ptr<PointerInteractionAnimator> &animator) {
    if (!animator) {
        return;
    }
    detail::animateUsingSpringBehavior(
        {1.0, 0.4},
        false,
        [animator] { animator->performAllAnimations(); },
        [animator](bool finished) { animator->performAllCompletions(finished); }
    );
}

void PointerInteraction::modifiersDidChangeInRegion(
    const std::shared_ptr<PointerRegion> &region, const PointerUpdate &update
) {
    updatePointerStyleForRegion(region, update, nullptr);
}

std::shared_ptr<PointerInteractionAnimator>
PointerInteraction::notifyDelegateWillEnterRegion(const std::shared_ptr<PointerRegion> &region) {
    auto animator = std::make_shared<PointerInteractionAnimator>();
    if (const auto delegate = this->delegate()) {
        delegate->willEnterRegion(*this, region, *animator);
    }
    return animator;
}

std::shared_ptr<PointerInteractionAnimator>
PointerInteraction::notifyDelegateWillExitRegion(const std::shared_ptr<PointerRegion> &region) {
    auto animator = std::make_shared<PointerInteractionAnimator>();
    if (const auto delegate = this->delegate()) {
        delegate->willExitRegion(*this, region, *animator);
    }
    return animator;
}

void PointerInteraction::updatePointerStyleForRegion(
    const std::shared_ptr<PointerRegion> &region,
    const PointerUpdate &update,
    const std::shared_ptr<PointerInteractionAnimator> &animator
) {
    (void)update;
    applyPointerStyle(pointerStyleForRegion(region), region, animator);
}

void PointerInteraction::applyPointerStyle(
    const std::optional<PointerStyle> &style,
    const std::shared_ptr<PointerRegion> &region,
    const std::shared_ptr<PointerInteractionAnimator> &animator
) {
    const auto view = this->view();
    const auto arbiter = view ? PointerArbiter::arbiterForView(*view) : nullptr;
    if (!arbiter) {
        return;
    }
    if (style && style->type() == PointerStyleType::Effect) {
        const auto effect = arbiter->contentEffectManager().compatibleEffectForKey(region, *style, [&] {
            return std::make_shared<PointerContentEffect>(*style, region, arbiter);
        });
        effect->setEntranceAnimator(animator);
        effect->begin();
        return;
    }
    // The effect source handler adds the arbiter's portal views to the window; UiUi's arbiter has none.
    arbiter->applyStyle(style, region);
    if (style) {
        runAlongsideAnimator(animator);
    }
}

std::shared_ptr<PointerRegion>
PointerInteraction::pointerRegionAtPoint(ipr::Point point, KeyModifierFlags modifiers) {
    std::shared_ptr<PointerRegion> result;
    PointerRegionRequest request;
    request.location = point;
    request.modifiers = modifiers;
    queryDelegateForRegionWithRequest(
        request, [&](const std::shared_ptr<PointerRegion> &region) { result = region; }, true
    );
    return result;
}

bool PointerInteraction::regionContainsCurrentHoverLocation(
    const std::shared_ptr<PointerRegion> &region
) const {
    if (!region) {
        return false;
    }
    const HoverDriver *active = nullptr;
    for (const auto &driver : drivers_) {
        if (driver->isActive()) {
            active = driver.get();
            break;
        }
    }
    const auto view = this->view();
    if (!active || !view) {
        return false;
    }
    auto location = active->locationInView(view);
    if (!location) {
        return false;
    }
    const auto reference = region->referenceView();
    if (reference && reference != view) {
        location = detail::pointerInteraction::convertPoint(*view, *location, reference);
        if (!location) {
            return false;
        }
    }
    return detail::pointerInteraction::rectContainsPoint(region->rect(), *location);
}

void PointerInteraction::queryDelegateForRegionWithRequest(
    const PointerRegionRequest &request,
    const std::function<void(const std::shared_ptr<PointerRegion> &)> &completion,
    bool forceSynchronous
) {
    const auto lifetime = shared_from_this();
    const auto view = this->view();
    const auto finish = [&](std::shared_ptr<PointerRegion> region) {
        if (region) {
            region->setGenerationID(generationID_);
            if (!region->referenceView()) {
                region->setReferenceView(view);
            }
            if (!forceSynchronous && !regionContainsCurrentHoverLocation(region)) {
                region.reset();
            }
        }
        completion(region);
    };
    const auto delegate = this->delegate();
    const auto defaultRegion = this->defaultRegion();
    defaultRegion->setRect(view ? view->bounds() : ipr::Rect{});
    if (!delegate) {
        finish(defaultRegion);
        return;
    }
    finish(delegate->regionForRequest(*this, request, defaultRegion));
}

std::optional<PointerStyle>
PointerInteraction::pointerStyleForRegion(const std::shared_ptr<PointerRegion> &region) {
    const auto delegate = this->delegate();
    if (!delegate) {
        const auto view = this->view();
        if (view && PointerArbiter::arbiterForView(*view)) {
            return PointerStyle::styleWithEffect(PointerEffect::effectWithPreview(TargetedPreview(view)));
        }
        // "Unable to create default pointer style for region ... since its view is not in a window."
        return std::nullopt;
    }
    return delegate->styleForRegion(*this, region);
}

} // namespace uiui
