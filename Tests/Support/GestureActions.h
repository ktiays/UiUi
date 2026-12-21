//
//  Created by ktiays on 2026/11/9.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Gestures/GestureRecognizer.h"
#include <functional>
#include <memory>
#include <utility>

namespace uiui::testing {
// A target whose action runs a test's function. A recognizer holds its targets weakly, as UIKit's does,
// so a test keeps the target alive for as long as it expects actions.
class ActionTarget {
    public:
    using Body = std::function<void(std::shared_ptr<GestureRecognizer>)>;

    explicit ActionTarget(Body body) : body_(std::move(body)) {}

    void perform(GestureRecognizer &recognizer) {
        body_(recognizer.shared_from_this());
    }

    private:
    Body body_;
};

[[nodiscard]] inline std::shared_ptr<ActionTarget>
addAction(const std::shared_ptr<GestureRecognizer> &recognizer, ActionTarget::Body body) {
    auto target = std::make_shared<ActionTarget>(std::move(body));
    recognizer->addTarget(target, &ActionTarget::perform);
    return target;
}
} // namespace uiui::testing
