//
//  Created by ktiays on 2026/9/19.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Gestures/GestureRecognizer.h"
#include <map>

namespace uiui {

class TapGestureRecognizer : public GestureRecognizer {
    public:
    explicit TapGestureRecognizer(unsigned tapsRequired = 1);

    unsigned numberOfTapsRequired() const {
        return tapsRequired_;
    }

    void setNumberOfTapsRequired(unsigned count);

    unsigned numberOfTouchesRequired() const {
        return touchesRequired_;
    }

    void setNumberOfTouchesRequired(unsigned count);

    // The buttons a pointer touch must hold to count; the primary button by default.
    EventButtonMask buttonMaskRequired() const {
        return buttonMaskRequired_;
    }

    // An empty mask throws std::invalid_argument, as UIKit asserts "buttonMaskRequired must be greater
    // than 0".
    void setButtonMaskRequired(EventButtonMask mask);

    bool acceptsPointer(const PointerEvent &event) const override;

    std::optional<ipr::Point> locationInView(const std::shared_ptr<View> &view = nullptr) const override;

    bool isGestureType(GestureType type) const override {
        return type == GestureType::Tap;
    }

    bool supportsTouchContinuation() const override {
        return false;
    }

    protected:
    void pointerEvent(const PointerEvent &event) override;

    void touchesBegan(const Touches &touches, const Event &event) override;

    // Every moved touch of a frame arrives in one call: the recognizer's contacts take their new
    // locations and the movement is evaluated once, with the last sample.
    void touchesMoved(const Touches &touches, const Event &event) override;

    void advanceTime(double timestamp) override;

    bool advancesWithTime() const override {
        return true;
    }

    void reset() override;

    private:
    // _buttonMaskRequired and _hasPointerTouch of the recognizer's UITapRecognizer.
    EventButtonMask buttonMaskRequired_ = EventButtonMask::Primary;
    bool hasPointerTouch_ = false;
    unsigned tapsRequired_;
    unsigned taps_ = 0;
    std::map<uint64_t, ipr::Point> points_;
    unsigned touchesRequired_ = 1;
    bool enoughTouches_ = false;
    double chordDeadline_ = 0;
    ipr::Point origin_;
    double deadline_ = 0;
};

} // namespace uiui
