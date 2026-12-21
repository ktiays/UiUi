//
//  Created by ktiays on 2026/9/19.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Gestures/GestureRecognizer.h"
#include "UiUi/Events/Internal/ScrollEvent/ScrollEvent.h"
#include <map>

namespace uiui {

class PanGestureRecognizer : public GestureRecognizer {
    public:
    ipr::Point translation() const {
        return translation_;
    }

    virtual ipr::Point velocity() const;

    unsigned minimumNumberOfTouches() const {
        return minimumTouches_;
    }

    void setMinimumNumberOfTouches(unsigned count);

    unsigned maximumNumberOfTouches() const {
        return maximumTouches_;
    }

    void setMaximumNumberOfTouches(unsigned count);

    void setTranslation(ipr::Point translation);

    bool setTranslation(ipr::Point translation, const std::shared_ptr<View> &view);

    virtual std::optional<ipr::Point> translationInView(const std::shared_ptr<View> &view) const;

    virtual std::optional<ipr::Point> velocityInView(const std::shared_ptr<View> &view) const;

    double hysteresis() const {
        return hysteresis_;
    }

    virtual void setHysteresis(double hysteresis);

    // UIPanGestureRecognizer.allowedScrollTypesMask: the scroll types the pan receives, none by default.
    ScrollTypeMask allowedScrollTypesMask() const {
        return allowedScrollTypesMask_;
    }

    void setAllowedScrollTypesMask(ScrollTypeMask mask) {
        allowedScrollTypesMask_ = mask;
    }

    // A pan receives scroll events through _scrollingChangedWithEvent:.
    bool conformsToScrollEventRespondable() const override {
        return true;
    }

    // A scroll event when the allowed scroll types include its type (1 << _scrollType); any other event as
    // UIGestureRecognizer answers.
    bool shouldReceiveEvent(const Event &event) const override;

    bool isGestureType(GestureType type) const override {
        return type == GestureType::Pan;
    }

    // The last centroid of the pan's touches (_lastSceneReferenceLocation), fractional.
    std::optional<ipr::Point> locationInView(const std::shared_ptr<View> &view = nullptr) const override;

    protected:
    void pointerEvent(const PointerEvent &event) override;

    // Every moved touch of a frame arrives in one call: the samples reach pointerEvent one by one, the
    // pan's own contacts last, and the centroid moves once, with the last of them.
    void touchesMoved(const Touches &touches, const Event &event) override;

    // Began seeds the first and last locations at the event's location, the last touch time and a touch
    // count of one, and processes a discrete scroll's delta at once; Changed processes the delta
    // (processScrollPhaseChanged); Ended ends a Began or Changed pan, after dropping the velocity samples
    // when more than DurationBetweenScrollChangeAndEndEventsToResetVelocity (0.13 s) passed since the last
    // change, and fails any other ("scrollEnded"); Cancelled fails the pan ("scrollCancelled": Cancelled
    // once it began). MayBegin and None do nothing.
    void scrollingChangedWithEvent(const detail::ScrollEvent &event) override;

    // The event's adjusted delta (accelerated, honoring the scroll direction preference; the iOSMac
    // preferences have no UiUi counterpart) moves the last unadjusted location, which
    // _centroidMovedTo:atTime:affectingTranslation: takes; a zero delta moves nothing (stifled deltas,
    // which would mark their axes, are not built). Then a Possible pan that should try to begin removes
    // its hysteresis from the translation and begins.
    void processScrollPhaseChanged(const detail::ScrollEvent &event);

    void reset() override;

    void willBeginAfterSatisfyingFailureRequirements() override;

    // The hysteresis a contact must move, per axis, before the gesture begins: scaled by
    // DiscreteScrollHysteresisScale (0.0001) while the pan's active scroll event is discrete. The view's
    // touch sloppiness factor is not built.
    virtual double movementThreshold() const;

    // Each axis of the translation gives up the hysteresis, without changing sign.
    void removeHysteresisFromTranslation();

    // Whether the gesture begins with the movement measured since the contact went down. A refusal keeps
    // the recognizer possible; it is asked again on the next movement. By default, for a touches event
    // enough touches must be down, and either axis must have moved the threshold. The type of the event it
    // is asked with is shouldTryToBeginEventType.
    virtual bool shouldTryToBegin(ipr::Point movement);

    // The type of the event _shouldTryToBeginWithEvent: is asked with: Scroll while a scroll event is
    // processed, Touches otherwise.
    EventType shouldTryToBeginEventType() const {
        return shouldTryToBeginEventType_;
    }

    // Sets the type for a call of shouldTryToBegin made with a scroll event outside
    // processScrollPhaseChanged (UIScrollViewPanGestureRecognizer's caught-deceleration check).
    void setShouldTryToBeginEventType(EventType type) {
        shouldTryToBeginEventType_ = type;
    }

    // The part of one sample's movement that counts. Subclasses remove a locked axis here.
    virtual ipr::Point adjustedMovement(ipr::Point movement, double timestamp);

    // A vector in the recognizer's own coordinates converted to `view`'s (null: unchanged), as
    // velocityInView converts the velocity.
    std::optional<ipr::Point> vectorInView(ipr::Point vector, const std::shared_ptr<View> &view) const;

    // Restarts the measurement, as setting the translation to zero before the gesture begins does.
    void restartMovement();

    // The movement since the contact went down, or since the measurement last restarted.
    ipr::Point movement() const {
        return travel_;
    }

    size_t numberOfTrackedTouches() const {
        return points_.size();
    }

    private:
    // UIPanGestureVelocitySample: the adjusted movement between two centroid samples and the time
    // between them.
    struct VelocitySample {
        ipr::Point displacement;
        double dt = 0;
    };

    void centroidMovedTo(ipr::Point location, double timestamp);

    // A sample shorter than a millisecond has no velocity.
    static ipr::Point convertVelocitySample(const std::optional<VelocitySample> &sample);

    std::map<uint64_t, ipr::Point> points_;
    // The pan's contacts of the current touchesMoved call whose samples are still to come.
    size_t deferredMoves_ = 0;
    unsigned minimumTouches_ = 1;
    unsigned maximumTouches_ = ~0u;
    ipr::Point travel_;
    std::optional<VelocitySample> velocitySample_;
    std::optional<VelocitySample> previousVelocitySample_;
    ipr::Point previousCentroid_;
    ipr::Point translation_;
    double previousTimestamp_ = 0;
    double hysteresis_ = 10;
    ScrollTypeMask allowedScrollTypesMask_ = ScrollTypeMask::None;
    EventType shouldTryToBeginEventType_ = EventType::Touches;
};

} // namespace uiui
