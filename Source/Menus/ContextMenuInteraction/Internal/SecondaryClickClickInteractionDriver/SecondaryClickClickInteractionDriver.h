//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Source/Menus/ContextMenuInteraction/Internal/ClickInteractionDriver/ClickInteractionDriver.h"
#include "Source/Menus/ContextMenuInteraction/Internal/SecondaryClickDriverGestureRecognizer/SecondaryClickDriverGestureRecognizer.h"
#include <memory>

namespace uiui::detail::contextMenu {

class SecondaryClickClickInteractionDriver final : public ClickInteractionDriver,
                                                   public GestureRecognizerDelegate {
    public:
    // The driver makes its recognizer with itself as the target (_handleGestureRecognizer:) and the
    // delegate.
    static std::shared_ptr<SecondaryClickClickInteractionDriver> create();

    void setDelegate(const std::shared_ptr<ClickInteractionDriverDelegate> &delegate) override {
        delegate_ = delegate;
    }

    std::shared_ptr<View> view() const override {
        return view_.lock();
    }

    // A new view takes the recognizer from the old one.
    void setView(const std::shared_ptr<View> &view) override;

    const std::shared_ptr<SecondaryClickDriverGestureRecognizer> &gestureRecognizer() const {
        return gestureRecognizer_;
    }

    // 1, which makes a context menu compact.
    unsigned driverStyle() const override {
        return 1;
    }

    bool isActive() const override {
        if (!gestureRecognizer_) {
            return false;
        }
        const auto state = gestureRecognizer_->state();
        return state == GestureState::Began || state == GestureState::Changed;
    }

    // The recognizer's location in the driver's view, converted to `space`; the zero point without a view.
    std::optional<ipr::Point> locationInCoordinateSpace(const std::shared_ptr<View> &space) const override;

    // The recognizer is disabled and enabled again.
    void cancelInteraction() override;

    bool shouldReceiveTouch(const GestureRecognizer &recognizer, const Touch &touch) override {
        return true;
    }

    bool shouldRecognizeSimultaneously(
        const GestureRecognizer &recognizer, const GestureRecognizer &other
    ) override {
        return true;
    }

    bool canCancel(const GestureRecognizer &recognizer, const GestureRecognizer &other) override {
        return false;
    }

    // The driver's recognizer waits for another contextual menu recognizer whose view is its view or an
    // ancestor of it.
    bool
    shouldBeRequiredToFailBy(const GestureRecognizer &recognizer, const GestureRecognizer &other) override;

    private:
    SecondaryClickClickInteractionDriver() = default;

    // Began attempts the secondary click; Cancelled ends the click (event 3).
    void handleGestureRecognizer();

    void attemptSecondaryClick();

    std::weak_ptr<ClickInteractionDriverDelegate> delegate_;
    std::weak_ptr<View> view_;
    std::shared_ptr<SecondaryClickDriverGestureRecognizer> gestureRecognizer_;
};

} // namespace uiui::detail::contextMenu
