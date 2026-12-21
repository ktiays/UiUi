//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/NavigationBar/Internal/GlassItemID.h"
#include "UiUi/Views/BarButtonItem/BarButtonItem.h"
#include <algorithm>

namespace uiui::detail::navigationBar {
BarButtonItemTransitionIdentity barButtonItemTransitionIdentity(const BarButtonItem &item) {
    using Kind = BarButtonItemTransitionIdentity::Kind;
    if (!item.identifier().empty()) {
        return {Kind::Identifier, item.identifier(), nullptr};
    }
    if (const auto custom = item.customView()) {
        return {Kind::CustomView, {}, custom.get()};
    }
    if (const auto image = item.image()) {
        return {Kind::Image, {}, image.get()};
    }
    if (!item.title().empty()) {
        return {Kind::Title, item.title(), nullptr};
    }
    return {Kind::Object, {}, &item};
}

BarButtonItemTransitionIdentity backButtonTransitionIdentity() {
    return {BarButtonItemTransitionIdentity::Kind::BackButton, "NavigationBarBackButton", nullptr};
}

GlassUnionID
sectionUnionID(const std::vector<GlassItemID> &items, unsigned section, unsigned &overflowCount) {
    GlassUnionID result;
    result.value = section;
    if (items.size() == 1) {
        result.kind = GlassUnionID::Kind::Item;
        result.item = items.front();
        return result;
    }
    const bool overflow = std::any_of(items.begin(), items.end(), [](const GlassItemID &id) {
        return id.identity.kind == BarButtonItemTransitionIdentity::Kind::Identifier &&
               id.identity.string == "OverflowBarButtonItem";
    });
    if (overflow) {
        result.kind = GlassUnionID::Kind::Overflow;
        result.value = overflowCount++;
    }
    return result;
}
} // namespace uiui::detail::navigationBar
