//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Menus/ContextMenu/Internal/LiquidMorph/ReparentingView/ReparentingView.h"
#include "UiUi/Application/Window.h"
#include "Scene/OpacityPairFilter.h"
#include "Scene/PortalLayer.h"

namespace uiui::detail::contextMenu {
std::shared_ptr<ReparentingView> ReparentingView::create(const std::shared_ptr<View> &source) {
    auto view = std::shared_ptr<ReparentingView>(new ReparentingView());
    if (source) {
        view->setBounds({0, 0, source->bounds().size.width, source->bounds().size.height});
        view->setCenter(source->center());
    }
    view->source_ = source;
    view->layer()->setName("ReparentingView");
    view->portal_ = std::make_shared<ipr::PortalLayer>();
    view->portal_->setName("MagicMorphAnimation.ReparentingPortal");
    view->portal_->setSourceLayer(source ? source->layer() : nullptr);
    view->portal_->setHidesSourceLayer(true);
    // The replay lands on the source's window position and transform, wherever the receiver is.
    // matchesAlpha is not set: the replay ignores the source's own opacity.
    view->portal_->setMatchesPosition(true);
    view->portal_->setMatchesTransform(true);
    view->layer()->addSublayer(view->portal_);
    View::performWithoutAnimation([&] { view->configureFilters(); });
    return view;
}

ReparentingView::~ReparentingView() = default;

void ReparentingView::configureFilters() {
    opacityPair_ = std::make_shared<ipr::OpacityPairFilter>();
    opacityPair_->setAmount(0);
    layer()->setFilters({opacityPair_});
}

void ReparentingView::layoutSubviews() {
    // The portal view fills the receiver.
    portal_->setFrame({0, 0, bounds().size.width, bounds().size.height});
}

std::shared_ptr<View> ReparentingView::hitTest(ipr::Point point) {
    if (!isUserInteractionEnabled() || isHidden() || alpha() < 0.01) {
        return nullptr;
    }
    const auto source = source_.lock();
    const auto window = this->window();
    if (!source || !window) {
        return nullptr;
    }
    const auto inWindow = convertPointToView(point, window);
    const auto inSource = inWindow ? window->convertPointToView(*inWindow, source) : std::nullopt;
    return inSource ? source->hitTest(*inSource) : nullptr;
}
} // namespace uiui::detail::contextMenu
