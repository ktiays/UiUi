//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/View/View.h"
#include <memory>

// The Pointer page: mouse and trackpad behaviour. Buttons and views with each pointer effect (automatic,
// highlight, lift and hover) and pointer shape (an I-beam, a rounded rectangle, a hidden pointer), a view
// with a region per cell, a segmented control, a navigation bar with bar buttons, a scroll view for wheel
// and trackpad scrolling, a pinch and rotation target, a secondary-click context menu, and a pointer lock
// toggle. A switch at the top asks the host for UiUi's drawn pointer (off by default), a UiUi design;
// while it is off, the browser and macOS hosts turn mouse presses into touches.
std::shared_ptr<uiui::View> makePointerDemo();
