//
//  Created by ktiays on 2026/9/23.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/View/View.h"
#include "Scene/PortalLayer.h"

namespace uiui::detail::navigationBar {
class HostedView final : public View {
    public:
    explicit HostedView(std::shared_ptr<View> source) : source_(std::move(source)) {
        portal_ = std::make_shared<ipr::PortalLayer>();
        portal_->setSourceLayer(source_->layer());
        layer()->addSublayer(portal_);
        setUserInteractionEnabled(false);
    }

    std::shared_ptr<View> source() const {
        return source_;
    }

    ipr::Size sizeThatFits(ipr::Size available) const override {
        return source_->sizeThatFits(available);
    }

    protected:
    void layoutSubviews() override {
        portal_->setFrame(bounds());
    }

    private:
    std::shared_ptr<View> source_;
    std::shared_ptr<ipr::PortalLayer> portal_;
};
} // namespace uiui::detail::navigationBar
