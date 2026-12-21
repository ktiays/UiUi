//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Controllers/NavigationController/Internal/VisualEffectBackdropView.h"
#include "Scene/BackdropLayer.h"

namespace uiui {
VisualEffectBackdropView::VisualEffectBackdropView()
    : backdropLayer_(std::make_shared<ipr::BackdropLayer>()) {
    layer()->setName("VisualEffectBackdropView");
    backdropLayer_->setName("VisualEffectBackdropLayer");
    layer()->addSublayer(backdropLayer_);
}

void VisualEffectBackdropView::setRenderMode(RenderMode mode) {
    renderMode_ = mode;
    // A disabled CABackdropLayer neither captures nor draws. An IPR backdrop layer without filters
    // draws nothing where it takes its capture (the capture is already there), which is what a
    // capture-only CABackdropLayer shows; later members of its group draw that capture.
    if (mode == RenderMode::Disabled) {
        backdropLayer_->removeFromSuperlayer();
    } else if (!backdropLayer_->superlayer()) {
        layer()->addSublayer(backdropLayer_);
    }
}

void VisualEffectBackdropView::setCaptureGroup(std::optional<std::string> name) {
    if (name == captureGroup_) {
        return;
    }
    captureGroup_ = name;
    backdropLayer_->setGroupName(std::move(name));
}

void VisualEffectBackdropView::layoutSubviews() {
    View::layoutSubviews();
    const auto size = bounds().size;
    backdropLayer_->setBounds({0, 0, size.width, size.height});
    backdropLayer_->setPosition({size.width / 2, size.height / 2});
}
} // namespace uiui
