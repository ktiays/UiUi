//
//  Created by ktiays on 2026/12/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/View/View.h"
#include <functional>
#include <memory>

namespace ipr {
class PortalLayer;
} // namespace ipr

namespace uiui {
class MultiLayerAssertion;
class Window;
} // namespace uiui

namespace uiui::detail::contextMenu {

struct PlatterHandoffState {
    double scale = 1;
    double scaleVelocity = 0;
    double shadowOpacity = 0;
    double shadowVelocity = 0;
    double radiusProgress = 0;
    double radiusVelocity = 0;
    ipr::Point offset;
    ipr::Rect sourceFrame;
};

// _UIMorphingPlatterView / _UIContentPlatterView: floating platter replaying a source view through a
// portal (hiding the source layer in place), optionally morphing along the preferred axis into a custom
// expanded preview view while managing continuous corner radii and drop shadow. Created during long-press
// highlight by GravityWellEffect and handed off intact into ContextMenuView / ContextMenuFlocker for
// seamless presentation and dismissal.
class MorphingPlatterView final : public View {
    public:
    static constexpr double shadowMaxOpacity = 0.3;
    static constexpr double shadowRadius = 20.0;
    static constexpr double minimumCornerRadius = 13.0;

    // Creates a platter attached to `window` for active highlight tracking.
    static std::shared_ptr<MorphingPlatterView>
    createForHighlight(const std::shared_ptr<View> &sourceView, const std::shared_ptr<Window> &window);

    // Creates a platter already in presentation mode (not yet added to a superview).
    static std::shared_ptr<MorphingPlatterView>
    createForPresentation(const std::shared_ptr<View> &sourceView);

    ~MorphingPlatterView() override;

    std::shared_ptr<View> sourceView() const {
        return sourceView_.lock();
    }

    ipr::Size collapsedSize() const {
        return collapsedSize_;
    }

    ipr::Size expandedSize() const {
        return expandedSize_;
    }

    bool hasExpandedPreview() const {
        return expandedPreviewView_ != nullptr;
    }

    const std::shared_ptr<View> &expandedPreviewView() const {
        return expandedPreviewView_;
    }

    // Installs a custom expanded preview view (from ContextMenuConfiguration::previewProvider) with its
    // resolved layout size. Morphing interpolates platter bounds between collapsedSize and expandedSize
    // while scaling both contents uniformly along the preferred morphing axis.
    void setExpandedPreview(std::shared_ptr<View> previewView, ipr::Size targetSize);

    // Highlight mode controls (driven by GravityWellEffect before handoff).
    void setHighlightProgress(double progress);

    void setSecondaryHighlightState(double progress, ipr::Point targetOffset);

    void endHighlight(bool animated, std::function<void()> onFinish = {});

    bool isEnding() const {
        return ending_;
    }

    // Stops GravityWellEffect's internal highlight springs while preserving the live portal, visual
    // state, and velocities so ContextMenuView or ContextMenuFlocker can adopt this exact view.
    PlatterHandoffState prepareForHandOff();

    // Presentation mode controls (driven by ContextMenuView / ContextMenuFlocker after handoff).
    void setPresentationAppearance(double shadowOpacity, double radiusProgress, double expansionProgress);

    // Computes the current source frame in `window` coordinates (if the source view is still attached).
    std::optional<ipr::Rect> currentSourceFrameInView(const std::shared_ptr<View> &targetView) const;

    // Detaches the portal, restores source visibility, releases assertions, and removes from superview.
    void tearDown();

    protected:
    void layoutSubviews() override;

    bool advanceAnimations(double timestamp) override;

    private:
    MorphingPlatterView();

    void buildAndAttach(
        const std::shared_ptr<View> &sourceView, const std::shared_ptr<Window> &window, bool handedOff
    );

    bool updateHighlightGeometry();

    void applyHighlightVisualState();

    void applyCornerRadiiAndShadow();

    void layoutMorphingContents();

    std::weak_ptr<View> sourceView_;
    std::shared_ptr<MultiLayerAssertion> multiLayerAssertion_;
    std::shared_ptr<View> collapsedClippingView_;
    std::shared_ptr<View> collapsedTransformView_;
    std::shared_ptr<ipr::PortalLayer> portalLayer_;
    std::shared_ptr<View> expandedClippingView_;
    std::shared_ptr<View> expandedTransformView_;
    std::shared_ptr<View> expandedPreviewView_;

    ipr::Size collapsedSize_;
    ipr::Size expandedSize_;
    ipr::CornerRadii sourceRadii_;
    ipr::CornerRadii targetCollapsedRadii_;
    ipr::CornerRadii expandedRadii_;
    ipr::Rect lastSourceFrame_;

    double scale_ = 1;
    double scaleVelocity_ = 0;
    double scaleTarget_ = 1;
    double shadowOpacity_ = 0;
    double shadowVelocity_ = 0;
    double shadowTarget_ = 0;
    double radiusProgress_ = 0;
    double radiusVelocity_ = 0;
    double radiusTarget_ = 0;
    double offsetX_ = 0;
    double offsetXVelocity_ = 0;
    double offsetXTarget_ = 0;
    double offsetY_ = 0;
    double offsetYVelocity_ = 0;
    double offsetYTarget_ = 0;
    double expansionProgress_ = 0;

    double timestamp_ = -1;
    bool handedOff_ = false;
    bool ending_ = false;
    bool tornDown_ = false;
    std::function<void()> onFinish_;
};

} // namespace uiui::detail::contextMenu
