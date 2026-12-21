//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Menus/ContextMenu/Internal/SymbolFallback.h"
#include <array>
#include <utility>

namespace uiui::detail::contextMenu {
std::string_view symbolFallbackText(std::string_view name) {
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 5> texts{{
        {"checkmark", "✓"},
        {"minus", "−"},
        {"chevron.forward", "›"},
        {"chevron.backward", "‹"},
        {"chevron.down", "⌄"},
    }};
    for (const auto &[symbol, text] : texts) {
        if (symbol == name) {
            return text;
        }
    }
    return {};
}
} // namespace uiui::detail::contextMenu
