//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Events/Event.h"
#include "UiUi/Events/InputEvents.h"
#include <string_view>

namespace uiui {
class Window;

class Responder : public std::enable_shared_from_this<Responder> {
    public:
    Responder() = default;

    Responder(const Responder &) = delete;

    Responder &operator=(const Responder &) = delete;

    virtual ~Responder() = default;

    virtual std::shared_ptr<Responder> nextResponder() const;

    virtual std::shared_ptr<Window> window() const;

    virtual bool canBecomeFirstResponder() const {
        return false;
    }

    virtual bool canResignFirstResponder() const {
        return true;
    }

    bool becomeFirstResponder();

    bool resignFirstResponder();

    bool isFirstResponder() const;

    virtual void touchesBegan(const Touches &touches, const Event &event);

    virtual void touchesMoved(const Touches &touches, const Event &event);

    virtual void touchesEnded(const Touches &touches, const Event &event);

    virtual void touchesCancelled(const Touches &touches, const Event &event);

    virtual bool handleKeyEvent(const KeyEvent &event);

    virtual bool canPerformAction(std::string_view action, const std::shared_ptr<Responder> &sender) const;

    virtual void
    performAction(std::string_view action, const std::shared_ptr<Responder> &sender, const Event *event);

    static bool sendAction(
        std::string_view action,
        const std::shared_ptr<Responder> &target,
        const std::shared_ptr<Responder> &sender,
        const Event *event = nullptr
    );
};
} // namespace uiui
