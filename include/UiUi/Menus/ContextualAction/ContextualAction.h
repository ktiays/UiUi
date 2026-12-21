//
//  Created by ktiays on 2026/12/5.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Colors/Color.h"
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace uiui {
class Image;
class View;

enum class ContextualActionStyle { Normal, Destructive };

class ContextualAction {
    public:
    using Completion = std::function<void(bool performed)>;
    using Handler = std::function<void(ContextualAction &, View &, Completion)>;

    ContextualAction(ContextualActionStyle style, std::string title, Handler handler)
        : title(std::move(title)), style_(style), handler_(std::move(handler)) {}

    ContextualActionStyle style() const {
        return style_;
    }

    const Handler &handler() const {
        return handler_;
    }

    std::string title;
    std::shared_ptr<const Image> image;
    std::optional<Color> backgroundColor;

    private:
    ContextualActionStyle style_;
    Handler handler_;
};
} // namespace uiui
