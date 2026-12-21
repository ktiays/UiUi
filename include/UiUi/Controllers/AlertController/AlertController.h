//
//  Created by ktiays on 2026/11/11.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Controllers/ViewController.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace uiui {
class AlertController;

namespace detail::alert {
class AlertView;
class AlertTransitioningDelegate;
} // namespace detail::alert

// UIAlertAction: a button of an alert, with its handler.
class AlertAction {
    public:
    // UIAlertActionStyle.
    enum class Style { Default, Cancel, Destructive };

    using Handler = std::function<void(AlertAction &)>;

    static std::shared_ptr<AlertAction> create(std::string title, Style style, Handler handler = {});

    const std::string &title() const {
        return title_;
    }

    Style style() const {
        return style_;
    }

    bool isEnabled() const {
        return enabled_;
    }

    void setEnabled(bool enabled);

    private:
    friend class AlertController;
    friend class detail::alert::AlertView;

    AlertAction(std::string title, Style style, Handler handler)
        : title_(std::move(title)), style_(style), handler_(std::move(handler)) {}

    std::string title_;
    Style style_;
    Handler handler_;
    bool enabled_ = true;
    std::weak_ptr<AlertController> controller_;
};

// UIAlertController in its alert style: a title, a message and actions in a glass card centred over the
// dimmed presenting view. Present it like any controller; an action's handler runs after the alert has
// been dismissed. Not built yet: the action sheet style (UIKit presents it in a popover), text fields and
// content view controllers.
class AlertController final : public ViewController {
    friend class AlertAction;

    public:
    // UIAlertControllerStyle.
    enum class Style { ActionSheet, Alert };

    static std::shared_ptr<AlertController>
    create(std::string title, std::string message, Style style = Style::Alert);

    ~AlertController() override;

    Style preferredStyle() const {
        return style_;
    }

    const std::string &message() const {
        return message_;
    }

    void setMessage(std::string message);

    // -addAction:: one cancel action at most.
    void addAction(const std::shared_ptr<AlertAction> &action);

    const std::vector<std::shared_ptr<AlertAction>> &actions() const {
        return actions_;
    }

    // -setPreferredAction:: one of the actions, drawn filled with the tint colour.
    void setPreferredAction(const std::shared_ptr<AlertAction> &action);

    std::shared_ptr<AlertAction> preferredAction() const {
        return preferredAction_;
    }

    protected:
    void loadView() override;

    private:
    friend class detail::alert::AlertView;

    AlertController(std::string title, std::string message, Style style);

    // The presenting controller dismisses the alert, and the action's handler runs in the dismissal's
    // completion.
    void dismissAnimated(bool animated, const std::shared_ptr<AlertAction> &triggeringAction);

    void contentChanged();

    std::string message_;
    Style style_;
    std::vector<std::shared_ptr<AlertAction>> actions_;
    std::shared_ptr<AlertAction> preferredAction_;
    std::shared_ptr<detail::alert::AlertView> alertView_;
    std::shared_ptr<detail::alert::AlertTransitioningDelegate> transitioningDelegate_;
    bool dismissing_ = false;
};
} // namespace uiui
