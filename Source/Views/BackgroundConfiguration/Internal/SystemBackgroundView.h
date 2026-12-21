//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/BackgroundConfiguration/BackgroundConfiguration.h"
#include "UiUi/Views/View/CornerMask.h"
#include "UiUi/Views/View/View.h"

namespace uiui::detail {
// The custom view and the fill inset by the configuration's insets (plus the owner's margins on the chosen
// edges), rounded on the masked corners.
class SystemBackgroundView final : public View {
    public:
    void setConfiguration(BackgroundConfiguration configuration);

    const BackgroundConfiguration &configuration() const {
        return configuration_;
    }

    // Corners a list layout rounds; only these take the corner radius.
    void setMaskedCorners(CornerMask corners, std::optional<double> cornerRadius);

    // The layout margins of the view the background belongs to.
    void setOwnerLayoutMargins(EdgeInsets margins);

    protected:
    void layoutSubviews() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    private:
    void updateFill();

    BackgroundConfiguration configuration_ = BackgroundConfiguration::clear();
    std::shared_ptr<View> fill_;
    std::shared_ptr<View> customView_;
    CornerMask maskedCorners_ = CornerMask::All;
    std::optional<double> listCornerRadius_;
    EdgeInsets ownerMargins_;
};
} // namespace uiui::detail
