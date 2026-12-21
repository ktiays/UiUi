//
//  Created by ktiays on 2026/12/5.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Gestures/GestureRecognizer.h"

namespace uiui::detail::list {
class SwipeDismissalGestureRecognizer final : public GestureRecognizer {
    public:
    using ShouldDismiss = std::function<bool(ipr::Point, bool touchUp)>;

    explicit SwipeDismissalGestureRecognizer(ShouldDismiss shouldDismiss);

    protected:
    void pointerEvent(const PointerEvent &event) override;

    private:
    ShouldDismiss shouldDismiss_;
    ipr::Point origin_;
};
} // namespace uiui::detail::list
