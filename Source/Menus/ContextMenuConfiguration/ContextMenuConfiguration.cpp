//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Menus/ContextMenuConfiguration/ContextMenuConfiguration.h"

namespace uiui {

ContextMenuConfiguration::ContextMenuConfiguration(
    std::string identifier, PreviewProvider previewProvider, ActionProvider actionProvider
)
    : identifier_(std::move(identifier)), previewProvider_(std::move(previewProvider)),
      actionProvider_(std::move(actionProvider)) {}

std::shared_ptr<ContextMenuConfiguration>
ContextMenuConfiguration::create(std::string identifier, ActionProvider actionProvider) {
    return create(std::move(identifier), {}, std::move(actionProvider));
}

std::shared_ptr<ContextMenuConfiguration> ContextMenuConfiguration::create(
    std::string identifier, PreviewProvider previewProvider, ActionProvider actionProvider
) {
    return std::shared_ptr<ContextMenuConfiguration>(new ContextMenuConfiguration(
        std::move(identifier), std::move(previewProvider), std::move(actionProvider)
    ));
}

} // namespace uiui
