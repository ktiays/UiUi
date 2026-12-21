//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/CollectionViewList/Internal/ListBackgroundView.h"
#include "UiUi/Views/CollectionViewList/ListLayoutAttributes.h"

namespace uiui::detail::list {
void ListBackgroundView::applyLayoutAttributes(const CollectionViewLayoutAttributes &attributes) {
    CollectionReusableView::applyLayoutAttributes(attributes);
    setUserInteractionEnabled(false);
    if (const auto &list = attributes.listAttributes()) {
        setBackgroundColor(list->backgroundColor);
    }
}
} // namespace uiui::detail::list
