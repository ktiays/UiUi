//
//  Created by ktiays on 2026/9/23.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Controllers/NavigationController/NavigationController.h"
#include "UiUi/Views/Button/Button.h"

// The first page of the navigation sample: pages push further pages, and their bar items open menus.
std::shared_ptr<uiui::ViewController> makeNavigationDemoPage(std::string title);

// The navigation sample in its own navigation controller, with controls that drive an interactive pop.
class NavigationDemo final : public uiui::View {
    public:
    static std::shared_ptr<NavigationDemo> create();

    std::shared_ptr<uiui::NavigationController> navigationController() const;

    protected:
    void layoutSubviews() override;

    void didMoveToWindow() override;

    private:
    void configure();

    std::shared_ptr<uiui::NavigationController> navigation_;
    std::vector<std::shared_ptr<uiui::Button>> controls_;
};
