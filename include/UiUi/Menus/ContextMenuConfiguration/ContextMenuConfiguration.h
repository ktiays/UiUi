//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Menus/Menu/Menu.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace uiui {

class View;

// UIContextMenuConfiguration: what a context menu interaction shows at a location. The optional preview
// provider builds a custom expanded preview view for rich presentations, and the action provider builds the
// menu when the menu is about to present; it receives the suggested elements (UiUi suggests none). A
// configuration whose menu is missing or shows nothing is not presented. Without a preview provider, a rich
// presentation previews the source view or collection item.
class ContextMenuConfiguration final {
    public:
    using PreviewProvider = std::function<std::shared_ptr<View>()>;
    using ActionProvider = std::function<
        std::shared_ptr<Menu>(const std::vector<std::shared_ptr<MenuElement>> &suggestedActions)>;

    static std::shared_ptr<ContextMenuConfiguration>
    create(std::string identifier, ActionProvider actionProvider);

    static std::shared_ptr<ContextMenuConfiguration>
    create(std::string identifier, PreviewProvider previewProvider, ActionProvider actionProvider);

    const std::string &identifier() const {
        return identifier_;
    }

    const PreviewProvider &previewProvider() const {
        return previewProvider_;
    }

    const ActionProvider &actionProvider() const {
        return actionProvider_;
    }

    private:
    ContextMenuConfiguration(
        std::string identifier, PreviewProvider previewProvider, ActionProvider actionProvider
    );

    std::string identifier_;
    PreviewProvider previewProvider_;
    ActionProvider actionProvider_;
};

} // namespace uiui
