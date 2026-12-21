//
//  Created by ktiays on 2026/11/11.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "KitGallery/Darwin/KitGallery/Components/Alert/AlertDemo.h"
#include "UiUi/Colors/Color.h"
#include "UiUi/Views/Button/Button.h"
#include "UiUi/Views/Label/Label.h"
#include <algorithm>

using namespace uiui;

namespace {
using Style = AlertAction::Style;

// The preview: the buttons sit in a controller's view, which presents the alerts over the preview.
class AlertDemo final : public View {
    public:
    static std::shared_ptr<AlertDemo> create() {
        auto demo = std::make_shared<AlertDemo>();
        demo->configure();
        return demo;
    }

    protected:
    void layoutSubviews() override {
        const auto size = bounds().size;
        controller_->view()->setFrame({0, 0, size.width, size.height});
        const double width = std::min(320.0, std::max(0.0, size.width - 32));
        const double x = (size.width - width) / 2;
        double y = 24;
        for (const auto &button : buttons_) {
            button->setFrame({x, y, width, 36});
            y += 40;
        }
        result_->setFrame({x, y + 12, width, 22});
    }

    private:
    void configure() {
        setBackgroundColor(Color::systemBackground());
        controller_ = std::make_shared<ViewController>();
        const auto content = controller_->view();
        addSubview(content);
        result_ = std::make_shared<Label>();
        result_->setTextColor(Color::secondaryLabel());
        result_->setTextAlignment(TextAlignment::Center);
        result_->setText("No action chosen yet.");
        const std::weak_ptr<Label> weakResult = result_;
        const std::weak_ptr<ViewController> weakController = controller_;
        for (const auto &sample : alertDemoSamples()) {
            auto button = std::make_shared<Button>(ButtonType::System);
            button->setTitle(sample.name);
            button->setAction([weakController, weakResult, &sample](auto) {
                if (const auto controller = weakController.lock()) {
                    presentDemoAlert(controller, sample, [weakResult](const std::string &title) {
                        if (const auto result = weakResult.lock()) {
                            result->setText("Chose “" + title + "”.");
                        }
                    });
                }
            });
            content->addSubview(button);
            buttons_.push_back(button);
        }
        content->addSubview(result_);
    }

    std::shared_ptr<ViewController> controller_;
    std::vector<std::shared_ptr<Button>> buttons_;
    std::shared_ptr<Label> result_;
};
} // namespace

const std::vector<AlertDemoSample> &alertDemoSamples() {
    // The first three are the alerts the UIKit measurements used.
    static const std::vector<AlertDemoSample> samples = {
        {"Actions", "One Action", "Saved", "Your changes have been saved.", {{"OK"}}},
        {"Actions",
         "Two Actions",
         "Title",
         "A message that explains what happens.",
         {{"Cancel", Style::Cancel}, {"OK"}}},
        {"Actions",
         "Three Actions",
         "Title",
         "A message that explains what happens.",
         {{"Delete", Style::Destructive}, {"Cancel", Style::Cancel}, {"OK"}}},
        {"Actions",
         "Long Action Titles",
         "Choose a Format",
         "Actions whose titles do not fit side by side are stacked.",
         {{"Keep Original Format"}, {"Convert to Most Compatible"}}},
        {"Action Styles",
         "Preferred Action",
         "Save Changes?",
         "Your edits will be lost if you don't save them.",
         {{"Cancel", Style::Cancel}, {"Save", Style::Default, true, true}}},
        {"Action Styles",
         "Destructive Action",
         "Delete Photo?",
         "This photo will be deleted from all your devices.",
         {{"Cancel", Style::Cancel}, {"Delete", Style::Destructive}}},
        {"Action Styles",
         "Disabled Action",
         "Sign In Required",
         "Continue is unavailable until you sign in.",
         {{"Cancel", Style::Cancel}, {"Continue", Style::Default, false}}},
        {"Text", "Title Only", "Turn Off Notifications?", "", {{"Cancel", Style::Cancel}, {"Turn Off"}}},
        {"Text", "Message Only", "", "A message without a title is set in the body style.", {{"OK"}}},
    };
    return samples;
}

std::shared_ptr<AlertController>
makeDemoAlert(const AlertDemoSample &sample, std::function<void(const std::string &)> chose) {
    auto alert = AlertController::create(sample.title, sample.message);
    for (const auto &item : sample.actions) {
        auto action = AlertAction::create(item.title, item.style, [chose](AlertAction &action) {
            if (chose) {
                chose(action.title());
            }
        });
        action->setEnabled(item.enabled);
        alert->addAction(action);
        if (item.preferred) {
            alert->setPreferredAction(action);
        }
    }
    return alert;
}

bool presentDemoAlert(
    const std::shared_ptr<ViewController> &presenter,
    const AlertDemoSample &sample,
    std::function<void(const std::string &)> chose
) {
    if (!presenter || !presenter->window()) {
        return false;
    }
    auto root = presenter;
    while (const auto parent = root->parentViewController()) {
        root = parent;
    }
    if (root->presentedViewController() || root->isTransitioning()) {
        return false;
    }
    presenter->present(makeDemoAlert(sample, std::move(chose)), true);
    return true;
}

std::shared_ptr<View> makeAlertDemo() {
    return AlertDemo::create();
}
