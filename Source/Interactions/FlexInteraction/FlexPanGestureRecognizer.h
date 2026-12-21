//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//
#pragma once
#include "UiUi/Gestures/GestureRecognizer.h"

namespace uiui::detail {
// Each flex interaction adds its own to its view's window, the path UIKit takes while the
// FlexGestureMultiplexerEnabled default is unset. Every touch it receives re-bases it to the centroid of
// its touches; any lift ends it. It supports touch continuation (no override), so a menu presented under a
// held touch begins its flex at the finger.
class FlexPanGestureRecognizer final : public GestureRecognizer {
    public:
    // CancelsTouchesInView NO, delaysTouchesEnded NO.
    FlexPanGestureRecognizer();

    // The location less the initial location converted into `view`; zero when the initial location does
    // not convert.
    std::optional<ipr::Point> translationInView(const std::shared_ptr<View> &view = nullptr) const;

    bool canPrevent(const std::shared_ptr<GestureRecognizer> &) const override;

    bool canBePreventedBy(const std::shared_ptr<GestureRecognizer> &) const override;

    bool canCancel(const std::shared_ptr<GestureRecognizer> &) const override;

    protected:
    // The initial location becomes -locationInView:nil (the centroid of all its touches), then
    // setState:Began, which a recognizer that has begun reports as Changed.
    void touchesBegan(const Touches &touches, const Event &event) override;

    // touchesMoved: is not overridden; the coordinator's ensureUpdated: reports each delivered move of an
    // active recognizer as Changed.
    void touchesMoved(const Touches &touches, const Event &event) override;

    void touchesEnded(const Touches &touches, const Event &event) override;

    void touchesCancelled(const Touches &touches, const Event &event) override;

    void reset() override;

    private:
    // _initialTouchLocation, in root coordinates.
    std::optional<ipr::Point> initialTouchLocation_;
};
} // namespace uiui::detail
