//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Gestures/ScreenEdgePanGestureRecognizer/ScreenEdgePanGestureRecognizer.h"

namespace uiui {
class NavigationContentPopGestureRecognizer final : public ScreenEdgePanGestureRecognizer,
                                                    public GestureRecognizerDelegate {
    public:
    NavigationContentPopGestureRecognizer();

    double timestamp() const {
        return timestamp_;
    }

    void setRightToLeft(bool enabled) {
        setEdges(enabled ? ScreenEdge::Right : ScreenEdge::Left);
    }

    bool acceptsPointer(const PointerEvent &event) const override;

    // The navigation back swipes are only their own kind, not pans, so views that restrict pans do not see
    // them as pans.
    bool isGestureType(GestureType type) const override {
        return type == GestureType::ParallaxTransitionPan;
    }

    bool needsDynamicDependentRequirementForGestureRecognizer(const GestureRecognizer &other) override;

    bool shouldRequireFailureOf(const GestureRecognizer &, const GestureRecognizer &other) override;

    protected:
    void pointerEvent(const PointerEvent &event) override;

    // The pan's scroll handling; the swipe records the event's time.
    void scrollingChangedWithEvent(const detail::ScrollEvent &event) override;

    // _resetHystersis, then the screen-edge pan's reset.
    void reset() override;

    bool shouldTryToBegin(ipr::Point translation) override;

    private:
    double direction() const {
        return edges() == ScreenEdge::Right ? -1 : 1;
    }

    double timestamp_ = 0;
};
} // namespace uiui
