//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Controllers/ViewController.h"

// The page of one gallery component, titled with its name. Most pages are inset grouped lists whose
// rows hold the component's variants; Scroll View and Collection View are the scrolling view itself,
// Navigation pushes onto the gallery's own stack, and Tab Bar and Liquid Lens fill the screen.
std::shared_ptr<uiui::ViewController> makeGalleryPage(size_t component);
