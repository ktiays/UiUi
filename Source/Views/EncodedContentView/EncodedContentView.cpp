//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/EncodedContentView/EncodedContentView.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"

namespace uiui {

EncodedContentView::EncodedContentView(std::string encoder)
    : content_(std::make_shared<ipr::EncodedContent>(std::move(encoder))) {
    layer()->setContent(content_);
}

EncodedContentView::~EncodedContentView() = default;

void EncodedContentView::setUpdateHandler(UpdateHandler handler) {
    updateHandler_ = std::move(handler);
    updateUpdateLink();
}

void EncodedContentView::setPaused(bool paused) {
    if (paused_ == paused) {
        return;
    }
    paused_ = paused;
    updateUpdateLink();
}

void EncodedContentView::didMoveToWindow() {
    View::didMoveToWindow();
    updateUpdateLink();
}

void EncodedContentView::traitCollectionDidChange(const TraitCollection &previous) {
    View::traitCollectionDidChange(previous);
    // An explicit drawable size is shown at the display's scale, as UIKit gives a view's layer the
    // screen's scale as its contentsScale.
    const double scale = traitCollection().displayScale;
    if (scale > 0) {
        content_->setScale(scale);
    }
}

void EncodedContentView::updateUpdateLink() {
    const auto currentWindow = window();
    const auto scene = currentWindow ? currentWindow->windowScene() : nullptr;
    if (!updateHandler_ || paused_ || !scene) {
        updateLink_.reset();
        linkedScene_.reset();
        return;
    }
    if (updateLink_ && linkedScene_.lock() == scene) {
        return;
    }
    std::weak_ptr<View> weakView = weak_from_this();
    updateLink_ = scene->createUpdateLink([weakView](const UpdateInfo &info) {
        const auto view = std::static_pointer_cast<EncodedContentView>(weakView.lock());
        if (view && view->updateHandler_) {
            // The handler may replace itself or pause the view; it runs on a copy.
            const auto handler = view->updateHandler_;
            handler(*view, info);
        }
    });
    linkedScene_ = scene;
}

} // namespace uiui
