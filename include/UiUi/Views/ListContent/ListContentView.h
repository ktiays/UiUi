//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/ImageView/ImageView.h"
#include "UiUi/Views/Label/Label.h"
#include "UiUi/Views/ListContent/ListContentConfiguration.h"

namespace uiui {
// Shows a ListContentConfiguration, as UIListContentView: the image at the leading margin, the
// text and secondary text beside it, stacked or side by side, the whole block centered vertically.
class ListContentView final : public View, public ContentView {
    public:
    explicit ListContentView(ListContentConfiguration configuration);

    std::shared_ptr<const ContentConfiguration> configuration() const override;

    void setConfiguration(std::shared_ptr<const ContentConfiguration> configuration) override;

    bool supportsConfiguration(const ContentConfiguration &configuration) const override;

    const ListContentConfiguration &listConfiguration() const {
        return configuration_;
    }

    // The frame of the text label in the view's bounds, where list separators start.
    ipr::Rect textLayoutFrame() const;

    ipr::Size sizeThatFits(ipr::Size size) const override;

    protected:
    void layoutSubviews() override;

    private:
    struct Layout {
        ipr::Rect image;
        ipr::Rect text;
        ipr::Rect secondaryText;
        ipr::Size block;
        double height = 0;
    };

    void applyConfiguration();

    EdgeInsets effectiveMargins() const;

    // _computeLayoutInfoForAvailableSpace: and the placement of layoutSubviews.
    Layout computeLayout(double width, double proposedHeight, bool place) const;

    ListContentConfiguration configuration_;
    std::shared_ptr<ImageView> imageView_;
    std::shared_ptr<Label> textLabel_;
    std::shared_ptr<Label> secondaryTextLabel_;
};
} // namespace uiui
