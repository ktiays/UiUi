//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "Source/Application/Internal/GlobalState.h"
#include "Source/Glass/GlassGroupView/GlassGroupView.h"
#include "UiUi/Views/View/View.h"
#include <vector>

namespace uiui::detail::navigationBar {
// The bar's platter container: every platter is one element of a single glass group whose contour is their
// SDF union (smoothness 12). A platter that grows out of or merges into a neighbor therefore shares its
// glass rather than drawing a separate glass surface. The platter views above the glass carry each element's
// geometry, flex, and glow while the container draws the shared glass.
class PlatterContainerView final : public View {
    public:
    PlatterContainerView();

    ~PlatterContainerView() override;

    // A platter that appears or disappears on its own: its whole group, glass included, springs its
    // opacity. An SDF element has no opacity of its own (IPR counts an element only at opacity zero or not
    // at all), so such a platter is drawn as a glass of its own at its opacity instead of as an element of
    // the union, and the material resolves for its laid-out size.
    struct FadingPlatter {
        glass::GlassShape shape;
        double opacity = 1;
        ipr::Size materialSize;
    };

    // The elements, in the container's coordinates, and the size the glass material resolves for;
    // then the platters that fade on their own.
    void setPlatterShapes(
        std::vector<glass::GlassShape> shapes, ipr::Size materialSize, std::vector<FadingPlatter> fading = {}
    );

    const std::vector<glass::GlassShape> &platterShapes() const;

    // The fading platters' glasses, in the order given to setPlatterShapes.
    const std::vector<std::shared_ptr<glass::GlassGroupView>> &fadingGlasses() const {
        return fadingGlasses_;
    }

    const glass::ResolvedGlass &resolvedGlass() const;

    // The container takes no touches; the items in its glass interaction views do.
    std::shared_ptr<View> hitTest(ipr::Point point) override;

    protected:
    void traitCollectionDidChange(const TraitCollection &previous) override;

    private:
    void resolveGlass();

    // Resolves the union's glass and the fading platters' again for a new appearance or tint amount.
    void refreshGlassMaterials();

    std::shared_ptr<glass::GlassGroupView> makeGlass() const;

    glass::ResolvedGlass resolvedGlassFor(ipr::Size size) const;

    std::shared_ptr<glass::GlassGroupView> glass_;
    ipr::Size materialSize_;
    std::vector<std::shared_ptr<glass::GlassGroupView>> fadingGlasses_;
    std::vector<ipr::Size> fadingMaterialSizes_;
    Subscription glassTintSubscription_;
};
} // namespace uiui::detail::navigationBar
