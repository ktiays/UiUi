//
//  Created by ktiays on 2026/11/11.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Controllers/AlertController/AlertController.h"
#include "UiUi/Views/View/View.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

// One alert of the Alert page: the row that presents it and the alert's content.
struct AlertDemoSample {
    struct Action {
        std::string title;
        uiui::AlertAction::Style style = uiui::AlertAction::Style::Default;
        bool enabled = true;
        bool preferred = false;
    };

    std::string section;
    std::string name;
    std::string title;
    std::string message;
    std::vector<Action> actions;
};

const std::vector<AlertDemoSample> &alertDemoSamples();

// The sample's alert; choosing an action reports its title to `chose` once the alert is dismissed.
std::shared_ptr<uiui::AlertController>
makeDemoAlert(const AlertDemoSample &sample, std::function<void(const std::string &)> chose);

// Presents the sample's alert from `presenter`'s root controller unless another presentation or a transition
// is in progress there. Returns whether it presented.
bool presentDemoAlert(
    const std::shared_ptr<uiui::ViewController> &presenter,
    const AlertDemoSample &sample,
    std::function<void(const std::string &)> chose
);

// The standalone preview the desktop gallery shows: a button for each sample over a controller that presents
// the alerts, and the title of the last chosen action.
std::shared_ptr<uiui::View> makeAlertDemo();
