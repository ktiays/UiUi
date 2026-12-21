//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Views/Control/Control.h"

namespace uiui {
struct TabBarItem;
}

namespace uiui::detail::tabBar {
class ItemView : public Control {
    public:
    explicit ItemView(const TabBarItem &item);

    ~ItemView() override;

    std::shared_ptr<ipr::Layer> normalTemplate() const {
        return normalTemplate_;
    }

    std::shared_ptr<ipr::Layer> selectedTemplate() const {
        return selectedTemplate_;
    }

    void setLift(double lift);

    protected:
    void layoutSubviews() override;

    void stateDidChange() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    private:
    std::shared_ptr<ipr::Layer> normalTemplate_;
    std::shared_ptr<ipr::Layer> selectedTemplate_;
};
} // namespace uiui::detail::tabBar
