//
//  Created by ktiays on 2026/12/5.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Menus/ContextualAction/ContextualAction.h"
#include "UiUi/Views/Button/Button.h"
#include <span>

namespace uiui::detail::list {
class SwipeActionButtonView final : public View {
    public:
    void configure(const ContextualAction &action);

    static void
    prepare(std::span<const std::shared_ptr<SwipeActionButtonView>> views, ipr::Size rowSize, double spacing);

    const std::shared_ptr<Button> &button() const {
        return button_;
    }

    double preferredWidth() const {
        return preferredWidth_;
    }

    void setExpandedAlignment(ButtonHorizontalAlignment alignment);

    protected:
    void layoutSubviews() override;

    private:
    enum class Content { Image, Title, ImageAndTitle };

    void applyConfiguration();

    std::shared_ptr<Button> button_;
    std::shared_ptr<Label> caption_;
    std::shared_ptr<const Image> image_;
    ButtonConfiguration configuration_;
    Content content_ = Content::Image;
    ipr::Size captionSize_;
    double preferredWidth_ = 0;
    double minimumButtonWidth_ = 0;
    double buttonHeight_ = 0;
    double groupHeight_ = 0;
    double captionHeight_ = 0;
    double expandedInset_ = 0;
    bool separateCaption_ = false;
    ButtonHorizontalAlignment alignment_ = ButtonHorizontalAlignment::Center;
};
} // namespace uiui::detail::list
