//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Source/Glass/GlassMaterialProvider/GlassMaterialProvider.h"
#include "Scene/ColorMatrixFilter.h"
#include "Scene/SDFEffect.h"
#include <vector>

namespace ipr {
class GlassBackgroundFilter;
class GlassForegroundFilter;
class SDFLayer;
} // namespace ipr

namespace uiui::detail::glass {
// Applying resolved inputs to the IPR filters that render them. Every glass in UiUi goes
// through these, whether it uses GlassLayers or composes its own stages, as the lens does.
void applyBackground(ipr::GlassBackgroundFilter &filter, const ResolvedGlass &glass);

void applyForeground(ipr::GlassForegroundFilter &filter, const ResolvedGlass &glass);

// The glass background's own drop shadow (Core Animation draws it in the glassBackground pass,
// outside the silhouette): inputShadowOpacity, inputShadowRadius, inputShadowOffset and the
// shadow color matrix's fill.
void applyDropShadow(ipr::GlassBackgroundFilter &filter, const ResolvedGlass &glass);

// The key and fill lights of the highlight effect for `glass`.
void applyHighlight(ipr::SDFKeyFillHighlightEffect &effect, const ResolvedGlass &glass);

double backdropScale(const ResolvedGlass &glass, double pixelLength);

// GlassMaterialProvider.BackgroundFilter.sdfBackdropMargin: the points by which the glass backdrop's
// capture extends beyond the glass (CABackdropLayer.marginWidth).
double sdfBackdropMargin(const ResolvedGlass &glass);

// The key and fill highlight effect with its fixed curvature and diffuse terms.
ipr::SDFKeyFillHighlightEffect makeHighlight();

// The vibrantColorMatrix the highlight composites through.
extern const ipr::ColorMatrix highlightVibrancy;

// Layers through which a resolved glass renders: the backdrop with glassBackground (including lighting
// and drop shadow) and the vibrant key and fill highlight. The owner supplies the contour fields and
// places the stages.
class GlassLayers {
    public:
    // `contour` shapes every stage and reads as the glass's shape (its effect becomes the output
    // effect); the highlight reads the shared element container through `highlightContour`, whose effect
    // becomes the key and fill highlight and which it masks the vibrancy with.
    GlassLayers(std::shared_ptr<ipr::SDFLayer> contour, std::shared_ptr<ipr::SDFLayer> highlightContour);

    ~GlassLayers();

    // Back to front: background, highlight.
    const std::vector<std::shared_ptr<ipr::Layer>> &stages() const {
        return stages_;
    }

    const std::shared_ptr<ipr::Layer> &highlightStage() const {
        return stages_[1];
    }

    void apply(const ResolvedGlass &glass);

    // The display scale the backdrop's capture scale is estimated for; zero is taken as one.
    void setDisplayScale(double displayScale);

    // The backdrop stage (the first): its bounds are the glass's, outset by its margin.
    const std::shared_ptr<ipr::Layer> &backdropStage() const {
        return stages_[0];
    }

    const ResolvedGlass &resolvedGlass() const {
        return glass_;
    }

    private:
    std::shared_ptr<ipr::GlassBackgroundFilter> background_;
    std::shared_ptr<ipr::SDFLayer> highlightContour_;
    ipr::SDFKeyFillHighlightEffect highlight_;
    std::vector<std::shared_ptr<ipr::Layer>> stages_;
    ResolvedGlass glass_;
    double displayScale_ = 1;
    bool applied_ = false;

    void applyBackdrop();
};
} // namespace uiui::detail::glass
