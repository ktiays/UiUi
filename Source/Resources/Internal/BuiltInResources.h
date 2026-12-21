//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include <cstdint>
#include <span>

namespace uiui::detail {
// The archive compiled from Resources/BuiltIn.json, in static storage.
std::span<const uint8_t> builtInResourceArchive();
} // namespace uiui::detail
