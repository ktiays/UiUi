//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Interactions/PointerInteraction/Internal/PointerEffectPlatterView/PointerEffectPlatterView.h"
#include "Scene/PortalLayer.h"
#include "Scene/ShapeLayer.h"

namespace uiui::detail {
namespace {
// A view drawing a filled path, the content view's mask.
class ShapeMaskView final : public View {
    public:
    explicit ShapeMaskView(const ipr::Path &path) {
        setUserInteractionEnabled(false);
        shape_ = std::make_shared<ipr::ShapeLayer>();
        shape_->setPath(path.data());
        shape_->setFills(true);
        shape_->setFillColor(ipr::Color{0, 0, 0, 1});
        layer()->addSublayer(shape_);
    }

    protected:
    void layoutSubviews() override {
        View::layoutSubviews();
        shape_->setFrame(bounds());
    }

    private:
    std::shared_ptr<ipr::ShapeLayer> shape_;
};
} // namespace

PointerEffectPlatterView::PointerEffectPlatterView(const TargetedPreview &preview)
    : targetedPreview_(preview) {
    setUserInteractionEnabled(false);
    layer()->setName("PointerEffectPlatterView");
}

PointerEffectPlatterView::~PointerEffectPlatterView() = default;

void PointerEffectPlatterView::setUp() {
    const auto size = targetedPreview_.size();
    setFrame({0, 0, size.width, size.height});
    const auto view = targetedPreview_.view();
    if (!view || !targetedPreview_.sourceViewIsInViewHierarchy() || contentView_) {
        return;
    }
    contentView_ = std::make_shared<View>();
    contentView_->setUserInteractionEnabled(false);
    contentView_->setHidden(portalSuppressed_);
    contentView_->layer()->setName("PointerEffectPlatterView.ContentPortal");
    portal_ = std::make_shared<ipr::PortalLayer>();
    portal_->setSourceLayer(view->outermostLayer());
    portal_->setHidesSourceLayer(!portalSuppressed_);
    portal_->setMatchesOpacity(true);
    portal_->setAllowsBackdropGroups(true);
    portal_->setHidesSourceLayerInOtherPortals(!portalSuppressed_);
    contentView_->layer()->addSublayer(portal_);
    const auto bounds = view->bounds();
    contentView_->setFrame({0, 0, bounds.size.width, bounds.size.height});
    portal_->setFrame({0, 0, bounds.size.width, bounds.size.height});
    addSubview(contentView_);
    updateContentMask();
}

void PointerEffectPlatterView::setPortalSuppressed(bool suppressed) {
    if (portalSuppressed_ == suppressed) {
        return;
    }
    portalSuppressed_ = suppressed;
    if (contentView_) {
        contentView_->setHidden(suppressed);
    }
    if (portal_) {
        portal_->setHidesSourceLayer(!suppressed);
        portal_->setHidesSourceLayerInOtherPortals(!suppressed);
    }
}

void PointerEffectPlatterView::setTargetedPreview(const TargetedPreview &preview) {
    if (preview == targetedPreview_) {
        return;
    }
    if (preview.view() != targetedPreview_.view()) {
        return;
    }
    targetedPreview_ = preview;
    updateContentMask();
}

void PointerEffectPlatterView::updateContentMask() {
    if (!contentView_) {
        return;
    }
    const auto &path = targetedPreview_.parameters().visiblePath;
    const auto view = targetedPreview_.view();
    if (!path || !view) {
        contentView_->setMask(nullptr);
        return;
    }
    const auto box = path->boundingBox().value_or(ipr::Rect{});
    const auto contentBounds = contentView_->bounds();
    contentView_->setFrame(
        {-box.origin.x, -box.origin.y, contentBounds.size.width, contentBounds.size.height}
    );
    auto mask = std::make_shared<ShapeMaskView>(*path);
    mask->setFrame(view->bounds());
    contentView_->setMask(mask);
}

void PointerEffectPlatterView::layoutSubviews() {
    View::layoutSubviews();
    if (!contentView_) {
        return;
    }
    const auto rect = bounds();
    const auto &path = targetedPreview_.parameters().visiblePath;
    if (path) {
        const auto box = path->boundingBox().value_or(ipr::Rect{});
        const auto contentBounds = contentView_->bounds();
        contentView_->setFrame(
            {-box.origin.x, -box.origin.y, contentBounds.size.width, contentBounds.size.height}
        );
    } else {
        contentView_->setCenter(
            {rect.origin.x + rect.size.width * 0.5, rect.origin.y + rect.size.height * 0.5}
        );
    }
}

} // namespace uiui::detail
