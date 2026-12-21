//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/TabBar/Internal/ContentView.h"
#include "Source/Views/TabBar/Internal/MaterialUtilities.h"
#include "Source/Views/TabBar/Internal/ItemView.h"
#include "UiUi/Views/TabBar/TabBar.h"
#include "Source/Glass/GlassMaterialProvider/GlassMaterialProvider.h"
#include "Scene/LayerOutput.h"
#include "Scene/VibrantColorMatrixFilter.h"

namespace uiui::detail::tabBar {
using namespace ipr;

struct ContentView::Storage {
    std::shared_ptr<VibrantColorMatrixFilter> normalFilter_;
    std::shared_ptr<VibrantColorMatrixFilter> selectedFilter_;
    std::shared_ptr<Layer> normal_ = std::make_shared<Layer>();
    std::shared_ptr<Layer> selected_ = std::make_shared<Layer>();
    std::shared_ptr<Layer> normalMask_ = std::make_shared<Layer>();
    std::shared_ptr<Layer> selectedMask_ = std::make_shared<Layer>();
    std::shared_ptr<Layer> normalGroup_ = std::make_shared<Layer>();
    std::shared_ptr<Layer> normalCopy_ = std::make_shared<Layer>();
    std::vector<std::shared_ptr<ItemView>> items_;
};

ContentView::ContentView() : storage_(std::make_unique<Storage>()) {
    auto &s = *storage_;
    layer()->setName("TabBarContent");
    s.normal_->setName("NormalTabContentSource");
    s.selected_->setName("SelectedTabContentSource");
    s.normal_->setCompositesInParent(false);
    // The templates are the vibrant layers' sublayers and composite normally: their alpha is the
    // coverage the matrix maps the backdrop under, their color plays no part.
    s.normal_->addSublayer(s.normalMask_);
    s.selected_->addSublayer(s.selectedMask_);
    for (bool selected : {false, true}) {
        auto filter = std::make_shared<VibrantColorMatrixFilter>();
        filter->setBackdropAware(true);
        (selected ? s.selectedFilter_ : s.normalFilter_) = filter;
        (selected ? s.selected_ : s.normal_)->setFilters({filter});
    }
    layer()->addSublayer(s.normal_);
    // The selected row retains platter coordinates. The lens's content portal hides it in place and
    // replays the vibrancy inside the lens, after the resting or lifted material has drawn; it is
    // not hidden itself, since a replay keeps its source's hidden state.
    layer()->addSublayer(s.selected_);
    s.normalGroup_->setIsolatesCompositing(true);
    s.normalGroup_->setName("NormalTabContentWithSelectionCutout");
    s.normalGroup_->addSublayer(s.normalCopy_);
    layer()->addSublayer(s.normalGroup_);
    resetCapture();
    updateAppearance();
}

ContentView::~ContentView() = default;

void ContentView::tintColorDidChange() {
    View::tintColorDidChange();
    updateAppearance();
}

void ContentView::traitCollectionDidChange(const TraitCollection &previous) {
    View::traitCollectionDidChange(previous);
    updateAppearance();
}

void ContentView::updateAppearance() {
    auto &s = *storage_;
    const auto style = traitCollection().userInterfaceStyle;
    const float bias = style == UserInterfaceStyle::Dark ? 0.9375f : -0.25f;
    s.normalFilter_->setColorMatrix({0.3125f, 0, 0,       0, bias, 0, 0.3125f, 0, 0, bias,
                                     0,       0, 0.3125f, 0, bias, 0, 0,       0, 1, 0});
    s.selectedFilter_->setColorMatrix(
        glass::GlassMaterialProvider::ResolvedStyleProvider::resolveAdaptiveColor(
            tintColor().components(traitCollection()), style
        )
    );
}

void ContentView::resetCapture() {
    auto &s = *storage_;
    s.normalCopy_->setContent(std::make_shared<LayerOutputContent>(std::make_shared<LayerOutput>(s.normal_)));
}

void ContentView::didMoveToWindow() {
    resetCapture();
}

void ContentView::setItems(const std::vector<TabBarItem> &items) {
    auto &s = *storage_;
    for (const auto &item : s.items_) {
        item->normalTemplate()->removeFromSuperlayer();
        item->selectedTemplate()->removeFromSuperlayer();
        item->removeFromSuperview();
    }
    s.items_.clear();
    for (const auto &item : items) {
        auto view = std::make_shared<ItemView>(item);
        view->setEnabled(item.enabled);
        addSubview(view);
        s.normalMask_->addSublayer(view->normalTemplate());
        s.selectedMask_->addSublayer(view->selectedTemplate());
        s.items_.push_back(view);
    }
}

std::vector<std::shared_ptr<Control>> ContentView::itemViews() const {
    return {storage_->items_.begin(), storage_->items_.end()};
}

std::shared_ptr<Layer> ContentView::selectedContent() const {
    return storage_->selected_;
}

void ContentView::layoutSubviews() {
    auto &s = *storage_;
    for (const auto &layer :
         {std::static_pointer_cast<Layer>(s.normal_),
          std::static_pointer_cast<Layer>(s.selected_),
          s.normalMask_,
          s.selectedMask_,
          s.normalGroup_,
          s.normalCopy_}) {
        layer->setFrame(bounds());
    }
}

void ContentView::layoutItems(const std::vector<Rect> &frames) {
    for (size_t i = 0; i < frames.size(); ++i) {
        storage_->items_[i]->setFrame(frames[i]);
        storage_->items_[i]->setNeedsLayout();
    }
}

std::shared_ptr<Layer> ContentView::contentCutoutContainer() const {
    return storage_->normalGroup_;
}

void ContentView::updateSelection(double lift) {
    auto &s = *storage_;
    for (const auto &item : s.items_) {
        item->setLift(lift);
    }
}
} // namespace uiui::detail::tabBar
