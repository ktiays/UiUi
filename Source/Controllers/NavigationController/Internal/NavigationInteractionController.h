//
//  Created by ktiays on 2026/9/23.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Controllers/Transition/PercentDrivenInteractiveTransition.h"
#include "Source/Controllers/NavigationController/Internal/NavigationPopGestureRecognizer.h"
#include "Source/Controllers/NavigationController/Internal/NavigationContentPopGestureRecognizer.h"
#include <array>

namespace uiui {
class NavigationController;

class NavigationInteractionController final
    : public PercentDrivenInteractiveTransition,
      public std::enable_shared_from_this<NavigationInteractionController> {
    public:
    explicit NavigationInteractionController(std::weak_ptr<NavigationController> navigation);

    void attach(const std::shared_ptr<View> &view);

    // The edge and the content pop run toward the leading edge of a right-to-left layout.
    void setShouldReverseLayoutDirection(bool reverse);

    std::shared_ptr<NavigationPopGestureRecognizer> gestureRecognizer() const {
        return gesture_;
    }

    std::shared_ptr<NavigationContentPopGestureRecognizer> contentGestureRecognizer() const {
        return contentGesture_;
    }

    void startInteractiveTransition(const std::shared_ptr<TransitionContext> &context) override;

    private:
    // The edge and the content pop recognizers' actions.
    void handleEdgePop(NavigationPopGestureRecognizer &gesture);

    void handleContentPop(NavigationContentPopGestureRecognizer &gesture);

    void handleGesture(const std::shared_ptr<PanGestureRecognizer> &gesture, double timestamp);

    void sample(bool first);

    std::weak_ptr<NavigationController> navigation_;
    std::shared_ptr<NavigationPopGestureRecognizer> gesture_;
    std::shared_ptr<NavigationContentPopGestureRecognizer> contentGesture_;
    std::shared_ptr<PanGestureRecognizer> activeGesture_;
    double eventTimestamp_ = 0;
    std::weak_ptr<TransitionContext> context_;
    std::array<double, 3> velocities_{};
    std::array<double, 3> accelerations_{};
    unsigned sampleCount_ = 0;
    bool hasChanged_ = false;
    bool edgeFlickPhase_ = false;
    double gestureProgress_ = 0;
    double totalDistance_ = 0;
    double previousTime_ = 0;
    double skipTime_ = 0;
    double previousDisplacement_ = 0;
    double previousVelocity_ = 0;
    double previousAcceleration_ = 0;
    double averageVelocity_ = 0;
    double averageAcceleration_ = 0;
    double direction_ = 1;
};
} // namespace uiui
