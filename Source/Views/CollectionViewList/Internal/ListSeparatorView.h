//
//  Created by ktiays on 2026/9/26.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionView/CollectionReusableView.h"

namespace uiui::detail::list {
// Element kinds for list row separators.
inline const std::string topSeparatorElementKind = "CollectionViewListLayoutElementKindTopSeparator";
inline const std::string bottomSeparatorElementKind = "CollectionViewListLayoutElementKindBottomSeparator";

// A decoration view filled with the list's separator color.
class ListSeparatorView final : public CollectionReusableView {
    protected:
    void applyLayoutAttributes(const CollectionViewLayoutAttributes &attributes) override;
};
} // namespace uiui::detail::list
