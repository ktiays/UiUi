//
//  Created by ktiays on 2026/12/5.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Gestures/PanGestureRecognizer/PanGestureRecognizer.h"

namespace uiui::detail::list {
class SwipeActionPanGestureRecognizer final : public PanGestureRecognizer {
    public:
    SwipeActionPanGestureRecognizer();

    bool isGestureType(GestureType type) const override;

    protected:
    bool shouldTryToBegin(ipr::Point movement) override;
};
} // namespace uiui::detail::list
