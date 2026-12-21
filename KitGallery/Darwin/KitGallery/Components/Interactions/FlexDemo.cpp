//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//
#include "KitGallery/Darwin/KitGallery/Components/Interactions/FlexDemo.h"
#include "UiUi/Interactions/FlexInteraction/FlexInteraction.h"
#include "UiUi/Views/Control/Control.h"

std::shared_ptr<uiui::View> makeFlexDemo() {
    auto root = std::make_shared<uiui::View>();
    root->setBackgroundColor({0.09, 0.11, 0.17, 1});
    const ipr::Rect frames[] = {{60, 80, 90, 70}, {210, 80, 180, 60}, {60, 220, 330, 170}};
    const ipr::Color colors[] = {{0.3, 0.42, 0.8, 1}, {0.24, 0.6, 0.57, 1}, {0.5, 0.32, 0.68, 1}};
    for (size_t i = 0; i < 3; ++i) {
        auto control = std::make_shared<uiui::Control>();
        control->setFrame(frames[i]);
        control->setBackgroundColor(uiui::Color(colors[i]));
        control->layer()->setCornerRadius(24);
        control->setClipsToBounds(true);
        auto flex = std::make_shared<uiui::FlexInteraction>();
        control->addInteraction(flex);
        root->addSubview(control);
        auto mark = std::make_shared<uiui::View>();
        mark->setFrame({20, 20, 28, 6});
        mark->setBackgroundColor({1, 1, 1, 0.8});
        mark->layer()->setCornerRadius(3);
        mark->setUserInteractionEnabled(false);
        control->addSubview(mark);
    }
    return root;
}
