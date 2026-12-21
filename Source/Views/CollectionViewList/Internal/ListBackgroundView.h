//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionView/CollectionReusableView.h"

namespace uiui::detail::list {
// A list section's background color decoration: it fills with the list's background color.
class ListBackgroundView final : public CollectionReusableView {
    protected:
    void applyLayoutAttributes(const CollectionViewLayoutAttributes &attributes) override;
};
} // namespace uiui::detail::list
