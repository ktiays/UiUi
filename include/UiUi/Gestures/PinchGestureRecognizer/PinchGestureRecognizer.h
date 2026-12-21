//
//  Created by ktiays on 2026/9/19.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Gestures/GestureRecognizer.h"
#include <map>

namespace uiui {

class PinchGestureRecognizer : public GestureRecognizer {
    public:
    PinchGestureRecognizer();

    ~PinchGestureRecognizer() override;

    void setScale(double value);

    double velocity() const;

    double scale() const {
        return scale_;
    }

    // The driver implements the touches methods and transformChangedWithEvent:, so touches and transform
    // events reach the pinch. The transform event touch compatibility applies only to Mapbox's views and
    // is not built.
    bool driverShouldReceiveEvent(const Event &event) const override {
        return event.type() == EventType::Touches || event.type() == EventType::Transform;
    }

    bool isGestureType(GestureType type) const override {
        return type == GestureType::Pinch;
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

    // The anchor point is the event's location; Began takes the current scale as the initial scale and
    // notes the event's time; Changed applies the event's scale times the initial scale; Ended ends a
    // recognizing pinch and fails any other; Cancelled fails it.
    void transformChangedWithEvent(const detail::TransformEvent &event) override;

    void reset() override;

    private:
    // The tracked contacts' moves of one frame, in order; the pair is evaluated with the last timestamp.
    void movePair(const std::vector<PointerEvent> &samples);

    void applyScale(double scale, ipr::Point location, double timestamp);

    struct Tracking;
    std::unique_ptr<Tracking> tracking_;
    double scale_ = 1;
};

} // namespace uiui
