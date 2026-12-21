//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Views/View/View.h"
#include "UiUi/Views/Control/Control.h"

namespace uiui {
struct TabBarItem;
}

namespace uiui::detail::tabBar {
class ContentView : public View {
    public:
    ContentView();

    ~ContentView() override;

    void setItems(const std::vector<TabBarItem> &items);

    std::vector<std::shared_ptr<Control>> itemViews() const;

    void layoutItems(const std::vector<ipr::Rect> &frames);

    void updateSelection(double lift);

    std::shared_ptr<ipr::Layer> contentCutoutContainer() const;

    std::shared_ptr<ipr::Layer> selectedContent() const;

    protected:
    void layoutSubviews() override;

    void didMoveToWindow() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    void tintColorDidChange() override;

    private:
    void resetCapture();

    void updateAppearance();

    struct Storage;
    std::unique_ptr<Storage> storage_;
};
} // namespace uiui::detail::tabBar
