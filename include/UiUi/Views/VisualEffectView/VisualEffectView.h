//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/View/View.h"
#include "UiUi/VisualEffects/BlurEffect.h"
#include "UiUi/VisualEffects/GlassContainerEffect.h"
#include "UiUi/VisualEffects/GlassEffect.h"
#include "UiUi/VisualEffects/VibrancyEffect.h"
#include "UiUi/VisualEffects/VisualEffect.h"
#include <memory>
#include <optional>
#include <string>

namespace ipr {
class BackdropLayer;
} // namespace ipr

namespace uiui::detail::glass {
class GlassGroupView;
} // namespace uiui::detail::glass

namespace uiui {

// Hosts a BlurEffect, VibrancyEffect, GlassEffect, or GlassContainerEffect and places client
// subviews inside its lazily created contentView.
class VisualEffectView : public View {
    public:
    // Views with the same backdrop group name and capture scale sample behind the first member.
    // A glass container owns the capture groups for glass in its content view.
    explicit VisualEffectView(
        std::shared_ptr<const VisualEffect> effect = nullptr,
        std::optional<std::string> backdropGroupName = std::nullopt
    );

    ~VisualEffectView() override;

    std::shared_ptr<VisualEffect> effect() const;

    // Copies `effect`, updates or animates the backing material, and clears any active blur, vibrancy, or
    // glass effect when nullptr.
    void setEffect(std::shared_ptr<const VisualEffect> effect);

    // UiUi design: draws this view's glass at a fixed tint amount, clear (0) to tinted (1), instead of the
    // system's Liquid Glass setting; nullopt follows the setting again. Glass inside a glass container is
    // drawn by the container, so it takes the container's.
    void setGlassTintAmountOverride(std::optional<double> amount);

    std::optional<double> glassTintAmountOverride() const;

    // Lazily creates and attaches the content container view above internal backdrop and overlay views.
    const std::shared_ptr<View> &contentView();

    // Rounds internal backdrop, overlay, content, and glass shapes without clipping outer shadows on
    // `layer`.
    void setContinuousCornerRadius(double radius);

    void setCornerRadius(double radius, bool continuous, CornerMask maskedCorners = CornerMask::All);

    double effectiveCornerRadius() const;

    std::shared_ptr<View> hitTest(ipr::Point point) override;

    // Internal inspection accessors for focused hierarchy and material tests.
    std::shared_ptr<detail::glass::GlassGroupView> glassGroupViewForTesting() const;

    std::shared_ptr<ipr::BackdropLayer> backdropLayerForTesting() const;

    std::shared_ptr<ipr::Layer> tintOverlayLayerForTesting() const;

    protected:
    void layoutSubviews() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    void didMoveToWindow() override;

    void didMoveFromWindow(
        const std::shared_ptr<View> &fromWindow, const std::shared_ptr<View> &toWindow
    ) override;

    bool advanceAnimations(double timestamp) override;

    private:
    void ensureConfigured();

    void applyEffectImmediate();

    void refreshGlassContainerAttachment();

    void notifyDescendantGlassViews();

    VisualEffectView *ancestorGlassContainerView() const;

    std::shared_ptr<detail::glass::GlassGroupView>
    ensureContainerGlassBucket(GlassEffectStyle style, const std::optional<Color> &tintColor);

    void refreshContainerBucketMaterials(bool force = false);

    // Resolves this view's glass effect again; standalone glass animates inside an animation block.
    void refreshGlass(const GlassEffect &glass);

    // Observes the system's glass tint amount while this view draws glass of its own.
    void updateGlassTintSubscription();

    void glassTintAmountDidChange();

    void syncCornerGeometry();

    void updateContentViewTraits();

    struct Storage;
    std::unique_ptr<Storage> storage_;
};

} // namespace uiui
