//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionView/CellConfigurationState.h"
#include <memory>

namespace uiui {
class View;
class ContentView;

// The content of a cell described as a value, as UIContentConfiguration: it makes the view that
// shows it and returns a copy updated for a cell's state.
class ContentConfiguration {
    public:
    virtual ~ContentConfiguration() = default;

    virtual std::shared_ptr<View> makeContentView() const = 0;

    virtual std::shared_ptr<const ContentConfiguration>
    updated(const CellConfigurationState &state) const = 0;
};

// A view that shows a content configuration, as UIContentView. Views adopt it next to View.
class ContentView {
    public:
    virtual ~ContentView() = default;

    virtual std::shared_ptr<const ContentConfiguration> configuration() const = 0;

    virtual void setConfiguration(std::shared_ptr<const ContentConfiguration> configuration) = 0;

    // Whether the view can show the configuration; one that cannot is replaced by a new view.
    virtual bool supportsConfiguration(const ContentConfiguration &configuration) const = 0;
};
} // namespace uiui
