//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Controllers/Transition/TransitionContext.h"
#include "UiUi/Controllers/Presentation/PresentationController.h"

namespace uiui {
class TransitionView final : public View {
    public:
    std::function<ipr::Rect(const std::shared_ptr<ViewController> &)> childFrame_;
    std::weak_ptr<TransitionContext> context_;
    std::weak_ptr<PresentationController> presentation_;

    protected:
    bool advanceAnimations(double timestamp) override;
    void layoutSubviews() override;
};
} // namespace uiui
