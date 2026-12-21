//
//  Created by ktiays on 2026/9/19.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Gestures/GestureRecognizer.h"
#include <map>

namespace uiui {

class RotationGestureRecognizer : public GestureRecognizer {
    public:
    RotationGestureRecognizer();

    ~RotationGestureRecognizer() override;

    void setRotation(double value);

    double velocity() const;

    double rotation() const {
        return rotation_;
    }

    // The driver implements the touches methods and transformChangedWithEvent:, so touches and transform
    // events reach the rotation.
    bool driverShouldReceiveEvent(const Event &event) const override {
        return event.type() == EventType::Touches || event.type() == EventType::Transform;
    }

    bool isGestureType(GestureType type) const override {
        return type == GestureType::Rotation;
    }

    // The base location while the recognizer has an active touches event, otherwise its driver's anchor
    // point converted from scene coordinates: the transform event's location (transformChangedWithEvent),
    // the origin before one.
    std::optional<ipr::Point> locationInView(const std::shared_ptr<View> &view = nullptr) const override;

    protected:
    void pointerEvent(const PointerEvent &event) override;

    // Every moved touch of a frame arrives in one call: both contacts take their new locations before
    // the pair is evaluated, once.
    void touchesMoved(const Touches &touches, const Event &event) override;

    // The anchor point is the event's location. Began sets the initial angle to zero and notes the event's
    // time. Changed keeps the previous velocity, counts a turn when the event's rotation jumps more than
    // π/2 from the current angle, and, once the rotation recognizes or the event's rotation exceeds
    // TransformEventRotationHysteresis (1°, as a float), takes the event's rotation as the current angle,
    // the velocity as the angle's change (turns included) over the time since the last event, and begins a
    // Possible rotation. Ended ends a recognizing rotation and fails any other; Cancelled fails it
    // (Cancelled once it began). The rotation reported is the initial angle less the current angle plus
    // the turns, so a counterclockwise event rotation reports a negative rotation.
    void transformChangedWithEvent(const detail::TransformEvent &event) override;

    void reset() override;

    private:
    // The tracked contacts' moves of one frame, in order; the pair is evaluated with the last timestamp.
    void movePair(const std::vector<PointerEvent> &samples);

    struct Tracking;
    std::unique_ptr<Tracking> tracking_;
    double rotation_ = 0;
};

} // namespace uiui
