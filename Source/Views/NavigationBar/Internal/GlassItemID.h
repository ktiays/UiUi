//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <compare>
#include <cstdint>
#include <string>
#include <vector>

namespace uiui {
class BarButtonItem;
}

namespace uiui::detail::navigationBar {
// The transition identity of a bar item: the first that applies of its identifier, its custom view, its
// system item, its image's identity, a non-empty title and the item object itself. The back button's
// identity is the fixed "NavigationBarBackButton".
struct BarButtonItemTransitionIdentity {
    enum class Kind : uint8_t { Identifier, CustomView, Image, Title, Object, BackButton };

    Kind kind = Kind::Object;
    std::string string;
    const void *object = nullptr;

    auto operator<=>(const BarButtonItemTransitionIdentity &) const = default;
};

BarButtonItemTransitionIdentity barButtonItemTransitionIdentity(const BarButtonItem &item);

BarButtonItemTransitionIdentity backButtonTransitionIdentity();

enum class NavigationButtonBarPosition : int { Leading = 0, Trailing = 1 };

// The ID of a bar item's glass element: the item's transition identity with the number of earlier items of
// the same identity in the whole bar plus 100 times its bar's position.
struct GlassItemID {
    BarButtonItemTransitionIdentity identity;
    int count = 0;

    auto operator<=>(const GlassItemID &) const = default;
};

// The union ID of a platter's elements: a single item's own element ID; for several items a running
// counter when one of them is the overflow item, otherwise the platter's section.
struct GlassUnionID {
    enum class Kind : uint8_t { Item, Section, Overflow };

    Kind kind = Kind::Section;
    GlassItemID item;
    unsigned value = 0;

    auto operator<=>(const GlassUnionID &) const = default;
};

// `overflowCount` is the counter shared by the bar's platters; `section` is the platter's own key.
GlassUnionID sectionUnionID(const std::vector<GlassItemID> &items, unsigned section, unsigned &overflowCount);
} // namespace uiui::detail::navigationBar
