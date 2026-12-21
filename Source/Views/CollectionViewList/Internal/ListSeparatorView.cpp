//
//  Created by ktiays on 2026/9/26.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/CollectionViewList/Internal/ListSeparatorView.h"
#include "UiUi/Views/CollectionViewList/ListLayoutAttributes.h"

namespace uiui::detail::list {
void ListSeparatorView::applyLayoutAttributes(const CollectionViewLayoutAttributes &attributes) {
    CollectionReusableView::applyLayoutAttributes(attributes);
    setUserInteractionEnabled(false);
    if (const auto &list = attributes.listAttributes()) {
        setBackgroundColor(list->separatorColor);
    }
}
} // namespace uiui::detail::list
