//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Menus/ContextMenu/Internal/LiquidMorph/MorphAnimationContainerView/MorphAnimationContainerView.h"
#include "Source/Glass/GlassGroupView/GlassGroupView.h"

namespace uiui::detail::contextMenu {
MorphAnimationContainerView::MorphAnimationContainerView()
    : positionTrackingView_(std::make_shared<View>()), kickView_(std::make_shared<View>()),
      glass_(std::make_shared<glass::GlassGroupView>()) {}

std::shared_ptr<MorphAnimationContainerView> MorphAnimationContainerView::create() {
    auto container = std::shared_ptr<MorphAnimationContainerView>(new MorphAnimationContainerView());
    container->buildHierarchy();
    return container;
}

void MorphAnimationContainerView::buildHierarchy() {
    // -initWithFrame:: the position-tracking view takes the bounds and the kick view the position-tracking
    // view's bounds. UIKit's are CATransformLayer-backed TransformViews; UiUi's morph writes no transform
    // into them, so plain views keep the structure.
    positionTrackingView_->setUserInteractionEnabled(false);
    kickView_->setUserInteractionEnabled(false);
    glass_->setUserInteractionEnabled(false);
    addSubview(positionTrackingView_);
    positionTrackingView_->addSubview(kickView_);
    kickView_->addSubview(glass_);
}

MorphAnimationContainerView::~MorphAnimationContainerView() = default;

void MorphAnimationContainerView::setName(const std::string &name) {
    layer()->setName(name);
    positionTrackingView_->layer()->setName(name + ".PositionTrackingView");
    kickView_->layer()->setName(name + ".KickView");
}

std::shared_ptr<View> MorphAnimationContainerView::hitTest(ipr::Point point) {
    // Nil where super answers the receiver.
    auto result = View::hitTest(point);
    return result.get() == this ? nullptr : result;
}

void MorphAnimationContainerView::layoutSubviews() {
    // The autoresizing mask 18 (flexible width and height) of both transform views.
    const ipr::Rect bounds{0, 0, this->bounds().size.width, this->bounds().size.height};
    positionTrackingView_->setFrame(bounds);
    kickView_->setFrame(bounds);
    glass_->setFrame(bounds);
}
} // namespace uiui::detail::contextMenu
