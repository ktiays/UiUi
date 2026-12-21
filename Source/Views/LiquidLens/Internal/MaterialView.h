//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Views/LiquidLens/LiquidLensView.h"
#include "UiUi/Views/View/View.h"
#include "Scene/ColorMatrix.h"
#include "UiUi/Interactions/FlexInteraction/FlexInteraction.h"

namespace uiui::detail::liquidLens {
class MaterialView : public View {
    public:
    MaterialView();

    ~MaterialView() override;

    void setSelectedContent(std::shared_ptr<ipr::Layer> content);

    void update(ipr::Rect lens, double lift, double expansion, FlexUpdate flex, bool small, bool warpsBelow);

    std::shared_ptr<ipr::Layer> materialLayer() const;

    /// Amount of the local/external handoff. At or above the pair filter's transparent cutoff
    /// the local replay contributes nothing and is detached from the material layer so it is not
    /// encoded; below it the replay is attached again.
    void setPortalProgress(double progress);

    /// Keeps the local replay attached regardless of progress. Measurement and test hook: the
    /// detached and retained renders must be pixel-identical.
    void setRetainsLocalPortal(bool retains);
    bool localPortalAttached() const;

    /// Whether the displacement warps that replay the selected row are clipped to the lens field
    /// frame (the default). Measurement and test hook: both renders must be pixel-identical.
    void setClipsWarpsToField(bool clips);

    /// Measurement and test control: retain the zero-opacity lifted material stages at rest.
    /// Their retained and detached renders must be pixel-identical.
    void setRetainsInactiveMaterialLayers(bool retains);

    // Unset, a solid resting fill uses UIKit's control foreground color.
    void setRestingBackgroundColor(std::optional<uiui::Color> color);

    void setRestingShadow(std::optional<LiquidLensRestingShadow> shadow);

    /// How many times each dependency group of `update` was applied. `update` compares its inputs
    /// per group and skips groups whose inputs did not change; tests observe that here.
    struct UpdateCounts {
        unsigned geometry = 0;
        unsigned appearance = 0;
        unsigned resting = 0;
    };

    UpdateCounts updateCounts() const;

    protected:
    void traitCollectionDidChange(const TraitCollection &previous) override;

    private:
    void updateLocalPortalAttachment();

    void updateMaterialLayerAttachment();

    ipr::ColorMatrix currentColorMatrixValue() const;

    void applyResting(double lift, bool small);
    struct Storage;
    std::unique_ptr<Storage> storage_;
};
} // namespace uiui::detail::liquidLens
