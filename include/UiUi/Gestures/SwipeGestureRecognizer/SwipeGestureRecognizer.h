//
//  Created by ktiays on 2026/9/19.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Gestures/GestureRecognizer.h"
#include <map>

namespace uiui {

enum class SwipeDirection : unsigned { Right = 1, Left = 2, Up = 4, Down = 8 };

inline SwipeDirection operator|(SwipeDirection a, SwipeDirection b) {
    return static_cast<SwipeDirection>(static_cast<unsigned>(a) | static_cast<unsigned>(b));
}

class SwipeGestureRecognizer : public GestureRecognizer {
    public:
    explicit SwipeGestureRecognizer(SwipeDirection direction = SwipeDirection::Right) {
        setDirection(direction);
    }

    SwipeDirection direction() const {
        return direction_;
    }

    void setDirection(SwipeDirection direction);

    unsigned numberOfTouchesRequired() const {
        return touchesRequired_;
    }

    void setNumberOfTouchesRequired(unsigned count);

    bool isGestureType(GestureType type) const override {
        return type == GestureType::Swipe;
    }

    // Where the swipe started (_startLocation); for several touches, the centroid of their starting
    // locations.
    std::optional<ipr::Point> locationInView(const std::shared_ptr<View> &view = nullptr) const override;

    protected:
    void pointerEvent(const PointerEvent &event) override;

    // Every moved touch of a frame arrives in one call: the recognizer's contacts take their new
    // locations and the movement is evaluated once, with the last sample.
    void touchesMoved(const Touches &touches, const Event &event) override;

    void reset() override;

    private:
    SwipeDirection direction_;
    unsigned touchesRequired_ = 1;
    bool pendingFailure_ = false;
    std::map<uint64_t, ipr::Point> points_, origins_;
    double started_ = 0;
};

} // namespace uiui
