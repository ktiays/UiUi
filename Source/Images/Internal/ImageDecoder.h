//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "Scene/ImageContent.h"
#include <span>

namespace uiui::detail {
std::shared_ptr<const ipr::ImageSource> decodeImage(std::span<const uint8_t> data);
}
