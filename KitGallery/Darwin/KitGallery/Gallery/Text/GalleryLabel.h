//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Views/Label/Label.h"
#include <string>

// A label in the system font for the gallery's own text; zero lines wraps as many lines as fit.
std::shared_ptr<uiui::Label>
makeGalleryLabel(std::string text, double fontSize, bool emphasized = false, size_t lines = 1);
