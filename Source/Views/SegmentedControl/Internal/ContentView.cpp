//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/SegmentedControl/Internal/ContentView.h"
#include "Source/Views/SegmentedControl/Internal/SegmentView.h"
#include "Scene/LayerOutput.h"
#include "UiUi/Views/Label/Label.h"
#include <algorithm>

namespace uiui::detail::segmentedControl {
Font titleFont(bool selected) {
    return Font::systemFont(13, selected ? FontWeight::Medium : FontWeight::Regular);
}

ipr::Size titleSize(const std::string &title) {
    const auto label = std::make_shared<Label>();
    label->setText(title);
    label->setFont(titleFont(false));
    const auto regular = label->intrinsicContentSize();
    label->setFont(titleFont(true));
    const auto medium = label->intrinsicContentSize();
    return {std::max(regular.width, medium.width), std::max(regular.height, medium.height)};
}

struct ContentView::Storage {
    std::shared_ptr<View> row_;
    std::vector<std::shared_ptr<SegmentView>> segments_;
    std::shared_ptr<ipr::Layer> displayed_ = std::make_shared<ipr::Layer>();
};

ContentView::ContentView() : storage_(std::make_unique<Storage>()) {
    setUserInteractionEnabled(false);
    layer()->setName("SegmentContentComposition");
    layer()->setIsolatesCompositing(true);
    auto &s = *storage_;
    s.displayed_->setName("SegmentContentCapture");
    layer()->addSublayer(s.displayed_);
}

ContentView::~ContentView() = default;

void ContentView::ensureRow() {
    auto &s = *storage_;
    if (s.row_) {
        return;
    }
    s.row_ = std::make_shared<View>();
    s.row_->setUserInteractionEnabled(false);
    s.row_->layer()->setName("SegmentContentRow");
    // The row draws through its capture and the lens's content portal, which hides it in place; it
    // is not hidden itself, since a replay keeps its source's hidden state.
    addSubview(s.row_);
    resetCapture();
}

void ContentView::resetCapture() {
    if (storage_->row_) {
        storage_->displayed_->setContent(
            std::make_shared<ipr::LayerOutputContent>(
                std::make_shared<ipr::LayerOutput>(storage_->row_->layer())
            )
        );
    }
}

void ContentView::didMoveToWindow() {
    resetCapture();
}

void ContentView::setSegments(const std::vector<Segment> &segments) {
    ensureRow();
    auto &s = *storage_;
    for (const auto &segment : s.segments_) {
        segment->removeFromSuperview();
    }
    s.segments_.clear();
    for (const auto &segment : segments) {
        auto view = std::make_shared<SegmentView>(segment);
        s.row_->addSubview(view);
        view->setObjectValue();
        view->finishInitialSegmentSetup();
        s.segments_.push_back(view);
    }
}

const std::vector<std::shared_ptr<SegmentView>> &ContentView::segmentViews() const {
    return storage_->segments_;
}

void ContentView::layoutSegments(const std::vector<ipr::Rect> &frames) {
    for (size_t index = 0; index < storage_->segments_.size(); ++index) {
        storage_->segments_[index]->setFrame(frames[index]);
    }
}

void ContentView::layoutSubviews() {
    ensureRow();
    storage_->row_->setFrame(bounds());
    storage_->displayed_->setFrame(bounds());
}

std::shared_ptr<ipr::Layer> ContentView::contentSource() const {
    return storage_->row_ ? storage_->row_->layer() : nullptr;
}

} // namespace uiui::detail::segmentedControl
