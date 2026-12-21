//
//  Created by ktiays on 2026/12/5.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Menus/ContextMenuInteraction/ContextMenuInteraction.h"

namespace uiui::detail::collectionView {
class CollectionViewContextMenuInteraction final : public ContextMenuInteraction {
    public:
    CollectionViewContextMenuInteraction();

    void cellWillBeReused(const std::shared_ptr<View> &cell);

    private:
    class Delegate;
    explicit CollectionViewContextMenuInteraction(std::shared_ptr<Delegate> delegate);

    std::shared_ptr<View> previewSourceAtLocation(ipr::Point location) const override;

    std::vector<std::shared_ptr<View>> secondaryPreviewSourcesAtLocation(ipr::Point location) const override;

    std::shared_ptr<Delegate> collectionDelegate_;
};
} // namespace uiui::detail::collectionView
