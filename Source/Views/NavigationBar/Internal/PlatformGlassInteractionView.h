//
//  Created by ktiays on 2026/9/23.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Views/View/View.h"
#include "UiUi/Interactions/FlexInteraction/FlexInteraction.h"

namespace uiui::detail::navigationBar {
// One platter's glass interaction view: it carries the platter's element geometry, its flex and flex glow,
// and hosts the item content of every bar that shows the platter, so the items take the platter's pulse,
// kick and flex with it. PlatterContainerView draws the glass for all platters.
class PlatformGlassInteractionView final : public View {
    public:
    PlatformGlassInteractionView();

    ~PlatformGlassInteractionView() override;

    void configureFlex(std::weak_ptr<View> owner, std::function<void()> didUpdate);

    // Relaxes the flex of a contact that another gesture took over.
    void cancelFlexContact();

    std::shared_ptr<View> hitTest(ipr::Point point) override;

    protected:
    void layoutSubviews() override;

    private:
    struct Storage;
    std::unique_ptr<Storage> storage_;
};
} // namespace uiui::detail::navigationBar
