//
//  Created by ktiays on 2026/12/5.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Gestures/GestureRecognizer.h"

namespace uiui::detail::contextMenu {
class TouchDurationObservingGestureRecognizer final : public GestureRecognizer {
    public:
    explicit TouchDurationObservingGestureRecognizer(bool pointer);

    bool readyToPresent() const;

    bool hasClickedDown() const {
        return clickedDown_;
    }

    double highlightProgress() const;

    bool canPrevent(const std::shared_ptr<GestureRecognizer> &) const override {
        return false;
    }

    std::optional<ipr::Point> locationInView(const std::shared_ptr<View> &view = nullptr) const override;

    protected:
    void pointerEvent(const PointerEvent &event) override;

    void advanceTime(double timestamp) override;

    bool advancesWithTime() const override {
        return start_.has_value();
    }

    void reset() override;

    private:
    double clickDownDuration() const;

    bool pointer_;
    std::optional<double> start_;
    ipr::Point origin_;
    ipr::Point location_;
    double force_ = 0;
    double multiplier_ = 1;
    double elapsed_ = 0;
    bool clickedDown_ = false;
};
} // namespace uiui::detail::contextMenu
