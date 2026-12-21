//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Events/Event.h"
#include "UiUi/Events/InputEvents.h"
#include <functional>

namespace uiui {

// The phase of a transform event and of each of its components.
enum class TransformPhase { None = 0, Began = 1, Changed = 2, Ended = 3, Cancelled = 4 };

namespace detail {

// Trackpad pinch, rotation, and two-finger translation event (`UITransformEvent`). UiUi maintains one
// per window gesture environment. The dispatcher populates it from host transform input, delivers it to
// gesture recognizers (hit-tested only on phase Began), and clears recognizers after None/Ended/Cancelled.
class TransformEvent : public Event, public std::enable_shared_from_this<TransformEvent> {
    public:
    using HitTest = std::function<std::vector<std::shared_ptr<GestureRecognizer>>(
        Event &event, const std::shared_ptr<View> &window, ipr::Point location
    )>;

    // See ScrollEvent::DeliveryHandler.
    using DeliveryHandler =
        std::function<void(GestureRecognizer &recognizer, const std::function<void()> &deliver)>;

    explicit TransformEvent(uint64_t identifier);

    uint64_t identifier() const {
        return identifier_;
    }

    void setHitTest(HitTest hitTest) {
        hitTest_ = std::move(hitTest);
    }

    void setDeliveryHandler(DeliveryHandler handler) {
        deliveryHandler_ = std::move(handler);
    }

    // An event in phase Ended, Cancelled or None first resets; then each component the input carries adds
    // its delta to the accumulated value and takes its phase. The translation also records the length of
    // its delta (_translationMagDelta). The translation component is read under the
    // ShouldIncludeTranslationHIDEvent preference, on by default. The device-space conversion of the
    // translation (by the event's interface orientation) is the host's.
    void
    setHIDEvent(const TransformFrame &frame, const std::shared_ptr<View> &window, double deliveryTimestamp);

    // None when every component is None; Cancelled when every component is Cancelled; Ended when every
    // component is None, Ended or Cancelled; Changed when any component is Changed; Began when any is
    // Began; otherwise None.
    TransformPhase phase() const;

    // 1 + s for the accumulated scale value s >= 0, and 1 / (1.9 (-s)^1.1 + 1) for s < 0.
    double scale() const;

    // The accumulated rotation, in radians, counterclockwise positive.
    double rotation() const {
        return rotation_;
    }

    ipr::Point translation() const {
        return translation_;
    }

    // The location in `view`'s coordinates, or in the window's for null.
    std::optional<ipr::Point> locationInView(const std::shared_ptr<View> &view) const;

    // The recognizers kept for the window, or, in phase Began, those the hit test at the location finds,
    // which are kept.
    std::vector<std::shared_ptr<GestureRecognizer>>
    gestureRecognizersForWindow(const View *window) const override;

    // _componentsChanged:withEvent: with no components. YES.
    bool sendEventToGestureRecognizer(GestureRecognizer &recognizer) override;

    // The recognizers kept for the window.
    std::vector<std::shared_ptr<GestureRecognizer>> keptGestureRecognizers() const;

    // The recognizer leaves the kept recognizers.
    void removeGestureRecognizer(const GestureRecognizer &recognizer);

    // The kept recognizers are dropped, without a cancellation.
    void removeGestureRecognizersFromWindows();

    // UiUi's cancellation of the window's input: each kept recognizer receives the event with every
    // component Cancelled, then the recognizers are dropped and the event resets. The scene forgets the
    // window of a transform sequence when it cancels input, so a recognizer left receiving one would never
    // see its end.
    void sendCancelledPhaseAndRemoveGestureRecognizers();

    private:
    void reset();

    uint64_t identifier_ = 0;
    HitTest hitTest_;
    DeliveryHandler deliveryHandler_;
    double scale_ = 0;
    double scaleDelta_ = 0;
    double rotation_ = 0;
    double rotationDelta_ = 0;
    ipr::Point translation_;
    double translationMagDelta_ = 0;
    TransformPhase scalePhase_ = TransformPhase::None;
    TransformPhase rotationPhase_ = TransformPhase::None;
    TransformPhase translationPhase_ = TransformPhase::None;
    ipr::Point sceneReferenceLocation_;
    std::weak_ptr<View> window_;
    mutable std::optional<std::vector<std::weak_ptr<GestureRecognizer>>> gestureRecognizers_;
};

} // namespace detail
} // namespace uiui
