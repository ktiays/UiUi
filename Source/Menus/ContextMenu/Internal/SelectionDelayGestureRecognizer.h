//
//  Created by ktiays on 2026/9/26.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Gestures/GestureRecognizer.h"
#include <optional>

namespace uiui::detail::contextMenu {
// It never recognizes. It fails 0.15 s after its touch begins, or at once when the touch ends, so a
// recognizer that requires its failure begins only then: a held row highlights after the delay, and a
// tap's highlight never shows.
class SelectionDelayGestureRecognizer final : public GestureRecognizer {
    public:
    static constexpr double delay = 0.15;

    protected:
    void touchesBegan(const Touches &touches, const Event &event) override;

    void touchesEnded(const Touches &touches, const Event &event) override;

    void touchesCancelled(const Touches &touches, const Event &event) override;

    void advanceTime(double timestamp) override;

    bool advancesWithTime() const override {
        return true;
    }

    void reset() override;

    private:
    std::optional<double> deadline_;
};
} // namespace uiui::detail::contextMenu
