//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/LiquidLens/Internal/MaterialView.h"
#include "Source/Views/LiquidLens/Internal/MaterialUtilities.h"
#include "Source/Glass/GlassLayers/GlassLayers.h"
#include "Scene/BackdropLayer.h"
#include "Scene/SDFElementLayer.h"
#include "Scene/PortalLayer.h"
#include "Scene/GlassBackgroundFilter.h"
#include "Scene/GlassForegroundFilter.h"
#include "Scene/VibrantColorMatrixFilter.h"
#include "Scene/DisplacementMapFilter.h"
#include "Scene/BlurFilter.h"
#include "Path/Path.h"
#include "Scene/ColorMatrixFilter.h"
#include "Scene/OpacityPairFilter.h"
#include "Source/Colors/Internal/ControlColors.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace uiui::detail::liquidLens {
using namespace ipr;
using ipr::Color;

struct MaterialView::Storage {
    std::shared_ptr<Layer> wrapper_ = std::make_shared<Layer>();
    /// Holds the material in place, kept out of drawing: the replays draw it.
    std::shared_ptr<Layer> placement_ = std::make_shared<Layer>();
    std::shared_ptr<PortalLayer> frontPortal_ = std::make_shared<PortalLayer>();
    /// Replay selected vibrancy after the lens material has drawn its backdrop.
    std::shared_ptr<PortalLayer> contentPortal_ = std::make_shared<PortalLayer>();
    std::shared_ptr<Layer> selectedContent_;
    std::shared_ptr<BackdropLayer> backgroundWarp_ = std::make_shared<BackdropLayer>();
    std::shared_ptr<BlurFilter> backgroundBlur_ = std::make_shared<BlurFilter>();
    std::shared_ptr<Layer> restingFill_ = std::make_shared<Layer>();
    std::shared_ptr<Layer> restingFillContent_ = std::make_shared<Layer>();
    std::optional<Color> restingFillColor_;
    std::shared_ptr<ColorMatrixFilter> restingMatrix_ = std::make_shared<ColorMatrixFilter>();
    std::shared_ptr<BackdropLayer> resting_ = std::make_shared<BackdropLayer>();
    std::shared_ptr<BackdropLayer> glass_ = std::make_shared<BackdropLayer>();
    std::shared_ptr<Layer> contentWarp_ = std::make_shared<Layer>();
    std::shared_ptr<Layer> materialWarp_ = std::make_shared<Layer>();
    std::shared_ptr<Layer> innerShadowView_ = std::make_shared<Layer>();
    std::shared_ptr<BackdropLayer> foreground_ = std::make_shared<BackdropLayer>();
    std::shared_ptr<Layer> highlight_ = std::make_shared<Layer>();
    std::shared_ptr<DisplacementMapFilter> backgroundDisplacement_ =
        std::make_shared<DisplacementMapFilter>();
    std::shared_ptr<DisplacementMapFilter> contentDisplacement_ = std::make_shared<DisplacementMapFilter>();
    std::shared_ptr<DisplacementMapFilter> materialDisplacement_ = std::make_shared<DisplacementMapFilter>();
    std::shared_ptr<GlassForegroundFilter> foregroundFilter_ = std::make_shared<GlassForegroundFilter>();
    std::vector<std::shared_ptr<SDFLayer>> lensFields_;
    std::optional<Size> restingSize_;
    std::optional<uiui::Color> restingBackgroundColor_;
    std::optional<LiquidLensRestingShadow> restingShadow_;

    // Last applied inputs of each `update` group; `nullopt` marks the group dirty. Setters that
    // feed a group without going through `update` reset its entry.
    struct GeometryInputs {
        Rect lens;
        bool operator==(const GeometryInputs &) const = default;
    };

    struct AppearanceInputs {
        Size lens;
        double lift;
        double expansion;
        bool small;
        bool warpsBelow;
        UserInterfaceStyle style;
        Color tint;
        bool operator==(const AppearanceInputs &) const = default;
    };

    struct RestingInputs {
        double lift;
        bool small;
        bool solid;
        Color color;
        bool hasShadow;
        Color shadowColor;
        double shadowOpacity;
        double shadowRadius;
        Size shadowOffset;
        UserInterfaceStyle style;
        bool operator==(const RestingInputs &) const = default;
    };

    std::optional<GeometryInputs> appliedGeometry_;
    std::optional<AppearanceInputs> appliedAppearance_;
    std::optional<RestingInputs> appliedResting_;
    UpdateCounts counts_;
    std::vector<std::pair<std::shared_ptr<Layer>, size_t>> liftedLayers_;
    bool retainsInactiveMaterialLayers_ = false;
    double portalProgress_ = 0;
    bool retainsLocalPortal_ = false;
    std::shared_ptr<OpacityPairFilter> opacityPair_ = std::make_shared<OpacityPairFilter>();
    std::shared_ptr<GlassBackgroundFilter> glassFilter_ = std::make_shared<GlassBackgroundFilter>();
    // The highlight field and its key and fill highlight effect.
    std::shared_ptr<SDFLayer> highlightField_;
    SDFKeyFillHighlightEffect highlightEffect_ = glass::makeHighlight();
    // The material warp's map: the content lensing height of the resolved glass.
    std::shared_ptr<SDFLayer> materialMap_;

    std::shared_ptr<SDFLayer> lensField(const std::shared_ptr<Layer> &parent) {
        auto result = field(parent);
        lensFields_.push_back(result);
        return result;
    }

    /// The glass displacement effect of a map of `height`, curvature 1.
    static SDFGlassDisplacementEffect displacementEffect(double height) {
        SDFGlassDisplacementEffect effect;
        effect.height = height;
        effect.curvature = 1;
        return effect;
    }

    /// A displacement map of `height` under `parent` whose element has `ovalization` as its
    /// gradientOvalization; several filters may share one.
    std::shared_ptr<SDFLayer>
    displacementMap(const std::shared_ptr<Layer> &parent, double height, double ovalization) {
        auto map = lensField(parent);
        map->setEffect(displacementEffect(height));
        static_cast<SDFElementLayer &>(*map->sublayers().front()).setGradientOvalization(ovalization);
        return map;
    }

    void displacement(
        const std::shared_ptr<Layer> &layer,
        const std::shared_ptr<DisplacementMapFilter> &filter,
        double height,
        double ovalization
    ) {
        filter->setMap(displacementMap(layer, height, ovalization));
        layer->setFilters({filter});
    }
};

MaterialView::MaterialView() : storage_(std::make_unique<Storage>()) {
    auto &s = *storage_;
    setUserInteractionEnabled(false);
    layer()->setName("LiquidLensMaterialView");
    s.wrapper_->setName("LiquidLensMaterial");
    // One contour field serves every stage that reads the lens shape (glass with its lighting,
    // foreground, shadow), and one 11.2 pt map serves both warps: the stages share the same
    // element at the same placement, so the shared field is what each would have rasterized.
    // Fields sit directly under the material, outside any stage that the exact-zero cull may skip.
    auto contour = s.lensField(s.wrapper_);
    contour->setName("LiquidLensContour");
    contour->setEffect(SDFOutputEffect{});
    constexpr double warpOvalization = 0.5;
    auto warpMap = s.displacementMap(s.wrapper_, 11.2, warpOvalization);
    warpMap->setName("LiquidLensWarpMap");
    s.displacement(s.backgroundWarp_, s.backgroundDisplacement_, 36, warpOvalization);
    s.backgroundWarp_->setFilters({s.backgroundDisplacement_, s.backgroundBlur_});
    s.wrapper_->addSublayer(s.backgroundWarp_);
    // A stretched 4 x 4 solid image: the fill's raster is independent of the lens size, so the lens can
    // resize every frame without re-rasterizing a path (and without the atlas rebuilds a changing slot
    // size forces). The contour comes from the rounded clip on restingFillContent_, while restingFill_
    // stays unclipped so an optional bounds-shaped punchout resting shadow can extend outside it.
    s.restingFillContent_->setContent(solidContent({1, 1, 1, 1}));
    s.restingFillColor_ = Color{1, 1, 1, 1};
    s.restingFill_->setName("LiquidLensRestingShadow");
    s.restingFillContent_->setName("LiquidLensRestingFill");
    s.backgroundWarp_->setName("LiquidLensBackgroundWarp");
    s.resting_->setName("LiquidLensRestingMaterial");
    s.glass_->setName("LiquidLensGlass");
    s.foreground_->setName("LiquidLensForeground");
    s.highlight_->setName("LiquidLensHighlight");
    s.restingFill_->setCornerCurve(CornerCurve::Continuous);
    s.restingFill_->setShadowPathIsBounds(true);
    s.restingFill_->setPunchoutShadow(true);
    s.restingFill_->setShadowOpacity(0);
    s.restingFillContent_->setCornerCurve(CornerCurve::Continuous);
    s.restingFillContent_->setClipToBounds(true);
    s.restingFill_->addSublayer(s.restingFillContent_);
    s.wrapper_->addSublayer(s.restingFill_);
    auto blur = std::make_shared<BlurFilter>();
    blur->setRadius(2);
    blur->setNormalizesEdges(true);
    auto matrix = s.restingMatrix_;

    auto restMask = std::make_shared<DisplacementMapFilter>();
    s.displacement(s.resting_, restMask, 0, 0);
    s.resting_->setFilters({blur, matrix, restMask});
    char groupName[64];
    std::snprintf(groupName, sizeof(groupName), "LiquidLensRestingMaterial.%p", static_cast<void *>(this));
    s.resting_->setGroupName(std::string(groupName));
    s.wrapper_->addSublayer(s.resting_);
    // The lens glass is the provider's control or slider glass, interpolated from identity by lift;
    // `update` applies it.
    const auto identity = glass::ResolvedGlass::identity();
    auto lensGlass = s.glassFilter_;
    lensGlass->setShape(contour);
    glass::applyBackground(*lensGlass, identity);
    s.glass_->setFilters({lensGlass});
    s.wrapper_->addSublayer(s.glass_);
    s.contentDisplacement_->setMap(warpMap);
    s.contentWarp_->setFilters({s.contentDisplacement_});
    s.contentPortal_->setName("SelectionContentPortal");
    s.contentPortal_->setMatchesOpacity(true);
    s.contentPortal_->setMatchesPosition(true);
    s.contentPortal_->setMatchesTransform(true);
    s.contentWarp_->addSublayer(s.contentPortal_);
    auto materialMap = s.displacementMap(s.wrapper_, 0, 0);
    materialMap->setName("LiquidLensMaterialMap");
    s.materialMap_ = materialMap;
    s.materialDisplacement_->setMap(materialMap);
    s.materialWarp_->setFilters({s.materialDisplacement_});
    s.materialWarp_->addSublayer(s.contentWarp_);
    s.innerShadowView_->setName("LiquidLensInnerShadow");
    s.innerShadowView_->setClipToBounds(true);
    s.innerShadowView_->setCornerCurve(CornerCurve::Continuous);
    s.innerShadowView_->setInvertsShadow(true);
    s.innerShadowView_->setShadowPathIsBounds(true);
    s.innerShadowView_->setShadowOpacity(0);
    s.materialWarp_->addSublayer(s.innerShadowView_);
    // The warps display the whole selected row's output, but their displacement is zero outside the lens
    // field (lens + 24) and samples at most 17.5 pt inward from the contour, so clipping them to
    // the field frame is exact and keeps their rasters lens-sized instead of bar-sized.
    s.contentWarp_->setClipToBounds(true);
    s.materialWarp_->setClipToBounds(true);
    s.wrapper_->addSublayer(s.materialWarp_);
    s.foregroundFilter_->setShape(contour);
    glass::applyForeground(*s.foregroundFilter_, identity);
    s.foreground_->setFilters({s.foregroundFilter_});
    s.wrapper_->addSublayer(s.foreground_);
    auto lensHighlight = s.lensField(s.highlight_);
    s.highlightField_ = lensHighlight;
    glass::applyHighlight(s.highlightEffect_, identity);
    lensHighlight->setEffect(s.highlightEffect_);
    // The highlight is an ordinary layer whose only filter is the vibrant matrix; the field composites
    // in it as the coverage the matrix maps what lies beneath under.
    lensHighlight->setCompositesInParent(true);
    auto lensVibrant = std::make_shared<VibrantColorMatrixFilter>();
    lensVibrant->setClampLimit(1);
    lensVibrant->setColorMatrix(glass::highlightVibrancy);
    s.highlight_->setFilters({lensVibrant});
    s.wrapper_->addSublayer(s.highlight_);
    // External subtle lens drop shadow is intentionally omitted because its visual contribution is
    // negligible while adding an extra pass.
    s.frontPortal_->setName("SelectionLensForegroundPortal");
    s.frontPortal_->setSourceLayer(s.wrapper_);
    s.frontPortal_->setHidesSourceLayer(true);
    s.frontPortal_->setHidesSourceLayerInOtherPortals(true);
    // The local replay stands in for UIKit's material drawn in place, whose resting backdrop is a
    // member of its named group (a portal without this keeps it out).
    s.frontPortal_->setAllowsBackdropGroups(true);
    s.frontPortal_->setFilters({s.opacityPair_});
    // UIKit draws the content wrapper in place under the lens's opacityPair filter and lifts it with a
    // portal that matches its position and transform. Here the local replay stands in for the in-place
    // drawing, so the material sits in place only to be matched: its holder is kept out of drawing, which
    // a replay does not inherit, since a replay copies only its source's own hidden state. The local
    // replay has the material's frame: Core Animation centres an unmatched replay on the portal's bounds
    // size times its anchor point, which puts the material's centre on its own (`update`).
    s.placement_->setName("LiquidLensMaterialPlacement");
    s.placement_->setCompositesInParent(false);
    s.placement_->addSublayer(s.wrapper_);
    layer()->addSublayer(s.placement_);
    layer()->addSublayer(s.frontPortal_);
    s.liftedLayers_ = {
        {contour, 0}, {s.backgroundWarp_, 2}, {s.glass_, 5}, {s.foreground_, 8}, {s.highlight_, 9}
    };
}

MaterialView::~MaterialView() = default;

std::shared_ptr<Layer> MaterialView::materialLayer() const {
    return storage_->wrapper_;
}

void MaterialView::setPortalProgress(double progress) {
    auto &s = *storage_;
    s.portalProgress_ = progress;
    s.opacityPair_->setAmount(progress);
    updateLocalPortalAttachment();
}

void MaterialView::setRetainsInactiveMaterialLayers(bool retains) {
    storage_->retainsInactiveMaterialLayers_ = retains;
    updateMaterialLayerAttachment();
}

void MaterialView::updateMaterialLayerAttachment() {
    auto &s = *storage_;
    const bool solid = s.appliedResting_ && s.appliedResting_->solid;
    const bool active =
        s.retainsInactiveMaterialLayers_ || !s.appliedAppearance_ || s.appliedAppearance_->lift > 0 || !solid;
    // A solid resting fill has no backdrop input. Keeping the unused backdrop in a captured
    // content row creates a dependency on the row's own output, even at zero opacity.
    if (solid) {
        s.resting_->removeFromSuperlayer();
    } else if (!s.resting_->superlayer()) {
        const auto &layers = s.wrapper_->sublayers();
        const auto fill = std::find(layers.begin(), layers.end(), s.restingFill_);
        s.wrapper_->insertSublayer(s.resting_, std::distance(layers.begin(), fill) + 1);
    }
    // UIKit clears ClearGlassView's background after unlift, and removes the below-glass backdrop. IPR's
    // background is explicit layers: detach those stages and their shared contour. A live resting backdrop
    // retains the original hierarchy: removing its siblings changes capture routing when multiple lenses
    // overlap. Restrict detachment to solid backgrounds. Keep both content displacement maps: amount zero
    // still applies their blue-channel mask.
    for (const auto &[layer, index] : s.liftedLayers_) {
        if (active) {
            if (!layer->superlayer()) {
                s.wrapper_->insertSublayer(layer, solid && index > 4 ? index - 1 : index);
            }
        } else {
            layer->removeFromSuperlayer();
        }
    }
}

void MaterialView::setClipsWarpsToField(bool clips) {
    auto &s = *storage_;
    s.contentWarp_->setClipToBounds(clips);
    s.materialWarp_->setClipToBounds(clips);
}

void MaterialView::setRetainsLocalPortal(bool retains) {
    storage_->retainsLocalPortal_ = retains;
    updateLocalPortalAttachment();
}

bool MaterialView::localPortalAttached() const {
    return storage_->frontPortal_->superlayer() != nullptr;
}

void MaterialView::updateLocalPortalAttachment() {
    auto &s = *storage_;
    // `OpacityPairFilter` outputs transparent for every input at or above its cutoff, so the
    // local replay is invisible there and its captures, fields and filters need not be encoded.
    const bool attached = s.retainsLocalPortal_ ||
                          static_cast<float>(s.portalProgress_) < OpacityPairFilter::kTransparentAmount;
    if (attached) {
        if (!s.frontPortal_->superlayer()) {
            layer()->addSublayer(s.frontPortal_);
        }
    } else if (s.frontPortal_->superlayer()) {
        s.frontPortal_->removeFromSuperlayer();
    }
}

void MaterialView::setRestingBackgroundColor(std::optional<uiui::Color> color) {
    storage_->restingBackgroundColor_ = std::move(color);
    storage_->appliedResting_.reset();
}

void MaterialView::setRestingShadow(std::optional<LiquidLensRestingShadow> shadow) {
    storage_->restingShadow_ = std::move(shadow);
    storage_->appliedResting_.reset();
}

void MaterialView::traitCollectionDidChange(const TraitCollection &previous) {
    View::traitCollectionDidChange(previous);
    if (const auto applied = storage_->appliedResting_) {
        applyResting(applied->lift, applied->small);
    }
}

void MaterialView::setSelectedContent(std::shared_ptr<Layer> content) {
    auto &s = *storage_;
    s.selectedContent_ = std::move(content);
    s.contentPortal_->setSourceLayer(s.selectedContent_);
    s.contentPortal_->setHidesSourceLayer(true);
}

MaterialView::UpdateCounts MaterialView::updateCounts() const {
    return storage_->counts_;
}

void MaterialView::update(
    Rect lens, double lift, double expansion, FlexUpdate flex, bool small, bool warpsBelow
) {
    auto &s = *storage_;
    lift = std::clamp(lift, 0.0, 1.0);
    // Each group re-applies only when its own inputs changed since the last application. The
    // groups are partitioned by what the setters below read, so an unchanged lens does not
    // re-push the filter recipe and a color or source change is not masked by static geometry.
    const Storage::GeometryInputs geometry{lens};
    if (s.appliedGeometry_ != geometry) {
        s.wrapper_->setFrame({0, 0, lens.size.width, lens.size.height});
        setGeometry(s.frontPortal_, {0, 0, lens.size.width, lens.size.height});
        s.contentPortal_->setFrame({0, 0, lens.size.width, lens.size.height});
        for (auto &field : s.lensFields_) {
            configureField(field, lens.size);
        }
        Layer *const sized[] = {s.backgroundWarp_.get(), s.resting_.get(), s.highlight_.get()};
        for (auto *layer : sized) {
            layer->setFrame({0, 0, lens.size.width, lens.size.height});
        }
        // Bounds origin -24 keeps children in lens-local coordinates while the layer covers the
        // field frame; see the constructor. The stages that read the shared contour cover the
        // field frame the same way: their raster extent is what the field child used to give
        // them, so the optical effects keep the room they draw into beyond the lens.
        Layer *const extendedLayers[] = {
            s.materialWarp_.get(), s.contentWarp_.get(), s.glass_.get(), s.foreground_.get()
        };
        for (auto *extended : extendedLayers) {
            extended->setBounds({-24, -24, lens.size.width + 48, lens.size.height + 48});
            extended->setPosition({lens.size.width / 2, lens.size.height / 2});
        }
        s.innerShadowView_->setFrame({0, 0, lens.size.width, lens.size.height});
        // CALayer.cornerRadius reads zero here; UIKit stores height / 2 in all four
        // CACornerRadii entries. shadowPathIsBounds includes those continuous corners.
        const double innerRadius = std::min(lens.size.width, lens.size.height) / 2;
        s.innerShadowView_->setCornerRadius(innerRadius);
        s.restingFill_->setFrame({0, 0, lens.size.width, lens.size.height});
        s.restingFillContent_->setFrame({0, 0, lens.size.width, lens.size.height});
        if (s.restingSize_ != lens.size) {
            s.restingFill_->setCornerRadius(lens.size.height / 2);
            s.restingFillContent_->setCornerRadius(lens.size.height / 2);
            s.restingSize_ = lens.size;
        }
        s.appliedGeometry_ = geometry;
        ++s.counts_.geometry;
    }
    const auto style = traitCollection().userInterfaceStyle;
    const auto tint = tintColor().components(traitCollection());
    const Storage::AppearanceInputs appearance{lens.size, lift, expansion, small, warpsBelow, style, tint};
    if (s.appliedAppearance_ != appearance) {
        s.backgroundDisplacement_->setAmount(small ? 50 - 41 * expansion : 9 * expansion);
        s.backgroundBlur_->setRadius(small ? std::max(0.0, 6 * (1 - expansion)) : 0);
        // The lifted content wrapper's displacement.
        s.contentDisplacement_->setAmount(-17.5 * lift);
        s.innerShadowView_->setShadowRadius(3 * lift);
        s.innerShadowView_->setShadowOffset({0, 7 * lift});
        s.innerShadowView_->setShadowOpacity(0.06 * lift);
        // Tails below half of one 8-bit level are snapped to zero so the exact-zero cull skips
        // the stage; the deviation on those frames is under 1 level per channel.
        const auto snapped = [](double value) { return value < 1.0 / 512 ? 0.0 : value; };
        s.backgroundWarp_->setOpacity(warpsBelow ? snapped(lift) : 0);
        // Material parameters interpolate independently of expansion geometry. In particular,
        // face opacity is already part of the filter: fading the layer again would square progress.
        const auto lifted = glass::GlassMaterialProvider::resolve(
            {small ? glass::GlassVariant::Slider : glass::GlassVariant::Control, lens.size, style, tint}
        );
        const auto material =
            glass::ResolvedGlass::interpolated(glass::ResolvedGlass::identity(), lifted, lift);
        glass::applyBackground(*s.glassFilter_, material);
        glass::applyForeground(*s.foregroundFilter_, material);
        glass::applyHighlight(s.highlightEffect_, lifted);
        s.highlightField_->setEffect(s.highlightEffect_);
        s.materialDisplacement_->setAmount(material.contentLensingAmount);
        s.materialMap_->setEffect(Storage::displacementEffect(lifted.contentLensingHeight));
        const double active = lift > 0 ? 1 : 0;
        s.glass_->setOpacity(active);
        s.foreground_->setOpacity(active);
        s.highlight_->setOpacity(snapped(lift));
        s.appliedAppearance_ = appearance;
        ++s.counts_.appearance;
    }
    applyResting(lift, small);
}

ColorMatrix MaterialView::currentColorMatrixValue() const {
    const auto build = [](float luminanceGain, float chromaGain, float bias) {
        constexpr float lumaRed = 0.2126f;
        constexpr float lumaGreen = 0.7152f;
        constexpr float lumaBlue = 0.0722f;
        const float lumaDiff = luminanceGain - chromaGain;
        const float r = lumaDiff * lumaRed;
        const float g = lumaDiff * lumaGreen;
        const float b = lumaDiff * lumaBlue;
        return ColorMatrix{
            chromaGain + r, g,              b,              0.0f, bias,
            r,              chromaGain + g, b,              0.0f, bias,
            r,              g,              chromaGain + b, 0.0f, bias,
            0.0f,           0.0f,           0.0f,           1.0f, 0.0f,
        };
    };
    const bool dark = traitCollection().userInterfaceStyle == UserInterfaceStyle::Dark;
    return dark ? build(0.87f, 1.20f, -0.07f) : build(1.13f, 1.20f, -0.20f);
}

void MaterialView::applyResting(double lift, bool small) {
    auto &s = *storage_;
    const bool solid = small || s.restingBackgroundColor_.has_value();
    const Color fill =
        s.restingBackgroundColor_.value_or(controlForegroundColor()).components(traitCollection());
    const bool hasShadow = solid && s.restingShadow_.has_value() && s.restingShadow_->opacity > 0;
    const Color shadowColor =
        hasShadow ? s.restingShadow_->color.components(traitCollection()) : Color{0, 0, 0, 1};
    const double shadowOpacity = hasShadow ? s.restingShadow_->opacity : 0;
    const double shadowRadius = hasShadow ? s.restingShadow_->radius : 0;
    const Size shadowOffset = hasShadow ? s.restingShadow_->offset : Size{};
    const auto style = traitCollection().userInterfaceStyle;
    const Storage::RestingInputs resting{
        lift, small, solid, fill, hasShadow, shadowColor, shadowOpacity, shadowRadius, shadowOffset, style
    };
    if (s.appliedResting_ != resting) {
        s.restingMatrix_->setColorMatrix(currentColorMatrixValue());
        const double restingOpacity = 1 - lift < 1.0 / 512 ? 0 : 1 - lift;
        s.resting_->setOpacity(solid ? 0 : restingOpacity);
        if (s.restingFillColor_ != fill) {
            s.restingFillContent_->setContent(solidContent(fill));
            s.restingFillColor_ = fill;
        }
        s.restingFill_->setShadowColor(shadowColor);
        s.restingFill_->setShadowOpacity(hasShadow ? shadowOpacity * restingOpacity : 0);
        s.restingFill_->setShadowRadius(shadowRadius);
        s.restingFill_->setShadowOffset({shadowOffset.width, shadowOffset.height});
        s.restingFillContent_->setOpacity(solid ? restingOpacity : 0);
        s.restingFill_->setOpacity(solid && restingOpacity > 0 ? 1 : 0);
        s.appliedResting_ = resting;
        updateMaterialLayerAttachment();
        ++s.counts_.resting;
    }
}
} // namespace uiui::detail::liquidLens
