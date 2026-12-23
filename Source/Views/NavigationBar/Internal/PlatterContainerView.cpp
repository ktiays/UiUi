//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/NavigationBar/Internal/PlatterContainerView.h"
#include <algorithm>

namespace uiui::detail::navigationBar {
PlatterContainerView::PlatterContainerView() : glass_(makeGlass()) {
    layer()->setName("NavigationBarPlatterContainer");
    glass_->layer()->setName("NavigationBarPlatterGlass");
    resolveGlass();
    glassTintSubscription_ =
        GlobalState::shared().observeGlassTintAmount([this] { refreshGlassMaterials(); });
}

PlatterContainerView::~PlatterContainerView() = default;

std::shared_ptr<glass::GlassGroupView> PlatterContainerView::makeGlass() const {
    auto glass = std::make_shared<glass::GlassGroupView>();
    glass->setUserInteractionEnabled(false);
    glass->setSmoothness(12);
    return glass;
}

void PlatterContainerView::setPlatterShapes(
    std::vector<glass::GlassShape> shapes, ipr::Size materialSize, std::vector<FadingPlatter> fading
) {
    if (!glass_->superview()) {
        // The glass is private and below the container's own layer, so the platter views, the
        // container's subviews, sit above it.
        insertPrivateSubview(glass_, 0);
    }
    glass_->setShapes(std::move(shapes));
    if (materialSize != materialSize_) {
        materialSize_ = materialSize;
        resolveGlass();
    }
    while (fadingGlasses_.size() > fading.size()) {
        fadingGlasses_.back()->removeFromSuperview();
        fadingGlasses_.pop_back();
        fadingMaterialSizes_.pop_back();
    }
    while (fadingGlasses_.size() < fading.size()) {
        auto glass = makeGlass();
        glass->layer()->setName("NavigationBarFadingPlatterGlass");
        // Above the union's glass and below the container's own layer: the private slots before the
        // original layer's.
        insertPrivateSubview(glass, 1 + fadingGlasses_.size());
        fadingGlasses_.push_back(glass);
        fadingMaterialSizes_.emplace_back();
    }
    for (size_t index = 0; index < fading.size(); ++index) {
        const auto &platter = fading[index];
        const auto &glass = fadingGlasses_[index];
        glass->setShapes({platter.shape});
        glass->setAlpha(std::clamp(platter.opacity, 0.0, 1.0));
        if (platter.materialSize != fadingMaterialSizes_[index]) {
            fadingMaterialSizes_[index] = platter.materialSize;
            glass->setResolvedGlass(resolvedGlassFor(platter.materialSize));
        }
    }
}

const std::vector<glass::GlassShape> &PlatterContainerView::platterShapes() const {
    return glass_->shapes();
}

std::shared_ptr<View> PlatterContainerView::hitTest(ipr::Point point) {
    auto result = View::hitTest(point);
    return result.get() == this ? nullptr : result;
}

const glass::ResolvedGlass &PlatterContainerView::resolvedGlass() const {
    return glass_->resolvedGlass();
}

void PlatterContainerView::traitCollectionDidChange(const TraitCollection &previous) {
    View::traitCollectionDidChange(previous);
    if (previous.userInterfaceStyle != traitCollection().userInterfaceStyle ||
        previous.displayScale != traitCollection().displayScale) {
        refreshGlassMaterials();
    }
}

void PlatterContainerView::refreshGlassMaterials() {
    resolveGlass();
    for (size_t index = 0; index < fadingGlasses_.size(); ++index) {
        fadingGlasses_[index]->setResolvedGlass(resolvedGlassFor(fadingMaterialSizes_[index]));
    }
}

void PlatterContainerView::resolveGlass() {
    // The container renders a single unified glass surface for its SDF union, resolved once for the
    // platters' laid-out size.
    glass_->setResolvedGlass(resolvedGlassFor(materialSize_));
}

glass::ResolvedGlass PlatterContainerView::resolvedGlassFor(ipr::Size size) const {
    // Platter containers use the regular glass variant.
    return glass::GlassMaterialProvider::resolve(
        {glass::GlassVariant::Regular,
         size,
         traitCollection().userInterfaceStyle,
         std::nullopt,
         traitCollection().displayScale}
    );
}
} // namespace uiui::detail::navigationBar
