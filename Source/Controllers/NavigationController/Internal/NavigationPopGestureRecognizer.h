//
//  Created by ktiays on 2026/9/23.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Gestures/ScreenEdgePanGestureRecognizer/ScreenEdgePanGestureRecognizer.h"

namespace uiui {
class NavigationPopGestureRecognizer final : public ScreenEdgePanGestureRecognizer,
                                             public GestureRecognizerDelegate {
    public:
    double timestamp() const {
        return timestamp_;
    }

    bool isGestureType(GestureType type) const override {
        return type == GestureType::ParallaxTransitionPan;
    }

    // The back recognizers wait for a shown menu's passthrough recognizer to fail.
    bool shouldRequireFailureOf(const GestureRecognizer &, const GestureRecognizer &other) override;

    protected:
    void pointerEvent(const PointerEvent &event) override;

    bool shouldTryToBegin(ipr::Point movement) override;

    // _resetHystersis, then the screen-edge pan's reset.
    void reset() override;

    private:
    double timestamp_ = 0;
};
} // namespace uiui
