//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Gestures/GestureRecognizer.h"

namespace uiui {
// Begins immediately and tracks one contact. A zero movement limit means unlimited.
class ContinuousSelectionGestureRecognizer : public GestureRecognizer {
    public:
    ipr::Point allowableMovement() const {
        return allowableMovement_;
    }

    void setAllowableMovement(ipr::Point value);

    std::optional<ipr::Point> locationInView(const std::shared_ptr<View> &view = nullptr) const override;

    std::optional<ipr::Point> translationInView(const std::shared_ptr<View> &view = nullptr) const;

    bool acceptsPointer(const PointerEvent &event) const override;

    protected:
    void touchesBegan(const Touches &touches, const Event &event) override;

    void touchesMoved(const Touches &touches, const Event &event) override;

    void touchesEnded(const Touches &touches, const Event &event) override;

    void touchesCancelled(const Touches &touches, const Event &event) override;

    void reset() override;

    private:
    std::weak_ptr<View> root_;
    std::optional<uint64_t> identifier_;
    ipr::Point origin_, location_, allowableMovement_;
};
} // namespace uiui
