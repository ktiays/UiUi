//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Source/Glass/GlassMaterialProvider/GlassMaterialProvider.h"
#include "UiUi/Views/View/View.h"
#include "Scene/SDFLayer.h"
#include <optional>
#include <string>
#include <vector>

namespace uiui::detail::glass {
// One element of a glass contour, in the view's coordinates.
struct GlassShape {
    ipr::Rect rect;
    double cornerRadius = 0;
    ipr::CornerCurve cornerCurve = ipr::CornerCurve::Continuous;
    // Per-corner radii in place of `cornerRadius`.
    std::optional<ipr::CornerRadii> cornerRadii;

    bool operator==(const GlassShape &) const = default;
};

// Glass group view backed by an SDF layer whose contour is the union of its tracked shapes.
// LiquidMorphAnimation can add elements to the group and apply union smoothness through gaussianRadius.
class GlassGroupView final : public View {
    public:
    explicit GlassGroupView(const std::optional<std::string> &backdropGroupName = std::nullopt);

    ~GlassGroupView() override;

    // Shapes outside the view's bounds still render; the material extent follows the shapes.
    void setShapes(std::vector<GlassShape> shapes);

    const std::vector<GlassShape> &shapes() const {
        return shapes_;
    }

    // UISDFView's tracked elements: an element of the contour that follows `view` wherever it is drawn.
    // UIKit's element matches the view's bounds, corner radius, radii, curve and hidden state
    // (CAMatchPropertyAnimation) and its position and transform (CAMatchMoveAnimation of the four bounds
    // corners, which Core Animation writes as the corner matrix of the mapped corners), so the glass stays
    // untransformed in the group and only its shape follows the view. The element is evaluated in the
    // group's coordinates on every change of the view's geometry.
    void addTrackedElement(const std::shared_ptr<View> &view);

    void removeTrackedElement(const std::shared_ptr<View> &view);

    // The shapes the contour is made of: the explicit shapes, then the tracked elements.
    const std::vector<GlassShape> &contourShapes() const {
        return contourShapes_;
    }

    // CASDFLayer's smoothness on the contour: the width of the angle-weighted smooth union of
    // neighbouring shapes; zero is their minimum. See ipr::SDFLayer::smoothness.
    void setSmoothness(double smoothness);

    // CASDFLayer's gaussianRadius on the contour; see ipr::SDFLayer::gaussianRadius.
    void setGaussianRadius(double radius);

    double gaussianRadius() const;

    void setResolvedGlass(const ResolvedGlass &glass);

    const ResolvedGlass &resolvedGlass() const;

    protected:
    void traitCollectionDidChange(const TraitCollection &previous) override;

    void layoutSubviews() override;

    private:
    void updateGeometry();

    void updateTrackedElements();

    struct Storage;
    std::unique_ptr<Storage> storage_;
    std::vector<GlassShape> shapes_;
    std::vector<GlassShape> contourShapes_;
};
} // namespace uiui::detail::glass
