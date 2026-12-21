//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include <string_view>

namespace uiui::detail::contextMenu {
// The text a decoration symbol is drawn as when the system resources are unavailable; empty for
// names the menu does not use.
std::string_view symbolFallbackText(std::string_view name);
} // namespace uiui::detail::contextMenu
