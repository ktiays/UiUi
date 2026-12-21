//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Menus/ContextMenuInteraction/ContextMenuInteraction.h"
#include <functional>

namespace uiui::detail::contextMenu {

class VariableGestureContextMenuInteraction final : public ContextMenuInteraction {
    public:
    using Presenter = std::function<bool()>;

    VariableGestureContextMenuInteraction(
        const std::shared_ptr<ContextMenuInteractionDelegate> &delegate, Presenter presenter
    );

    bool presentOnTouchDown() const {
        return presentOnTouchDown_;
    }

    // A change sets the drivers again.
    void setPresentOnTouchDown(bool presentOnTouchDown);

    bool prefersCompactAppearance() const {
        return prefersCompactAppearance_;
    }

    void setPrefersCompactAppearance(bool prefers) {
        prefersCompactAppearance_ = prefers;
    }

    // Compact when the control prefers it and UIContextMenuInteraction's answer is not unknown.
    ContextMenuInteractionAppearance menuAppearance() const override;

    // The drivers are set before UIContextMenuInteraction's.
    void didMoveToView(const std::shared_ptr<View> &view) override;

    protected:
    std::vector<ClickInteractionDriverKind> interactionDrivers() const override;

    bool presentMenuForConfiguration(const std::shared_ptr<ContextMenuConfiguration> &configuration) override;

    private:
    Presenter presenter_;
    bool presentOnTouchDown_ = false;
    bool prefersCompactAppearance_ = false;
};

} // namespace uiui::detail::contextMenu
