//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Gestures/GestureRecognizer.h"

namespace uiui::detail {
// Why a passthrough contact ended.
enum class PassthroughEndReason {
    None = 0,
    Hold = 1,
    Tap = 2,
    ModifiedTap = 3,
    Drag = 4,
    SecondaryButton = 5
};

// Observes contacts that pass through a view to the content behind it, on the window, without cancelling
// or delaying their delivery. It ends once the contact moves 10 points (a drag), or when it lifts: a tap
// within 1.5 s, a hold after that. Nothing prevents it.
class PassthroughScrollGestureRecognizer final : public GestureRecognizer {
    public:
    PassthroughScrollGestureRecognizer();

    PassthroughEndReason endReason() const {
        return endReason_;
    }

    ipr::Point startLocation() const {
        return start_;
    }

    bool canBePreventedBy(const std::shared_ptr<GestureRecognizer> &other) const override;

    bool supportsTouchContinuation() const override {
        return false;
    }

    protected:
    void touchesBegan(const Touches &touches, const Event &event) override;

    void touchesMoved(const Touches &touches, const Event &event) override;

    void touchesEnded(const Touches &touches, const Event &event) override;

    void touchesCancelled(const Touches &touches, const Event &event) override;

    void reset() override;

    private:
    void end(PassthroughEndReason reason);

    std::optional<uint64_t> identifier_;
    ipr::Point start_;
    double startTime_ = 0;
    PassthroughEndReason endReason_ = PassthroughEndReason::None;
};
} // namespace uiui::detail
