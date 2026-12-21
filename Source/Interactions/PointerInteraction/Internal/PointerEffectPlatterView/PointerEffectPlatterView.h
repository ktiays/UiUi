//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Interactions/PointerInteraction/PointerShape.h"
#include "UiUi/Interactions/TargetedPreview/TargetedPreview.h"
#include "UiUi/Views/View/View.h"
#include <optional>

namespace ipr {
class PortalLayer;
}

namespace uiui::detail {

// The view a content effect transforms in place of its preview's view. It is installed in the preview's
// container above the view and holds a portal of the view that hides it, masked by the preview's visible
// path.  Not built: the shadow view, the tint view with its luma tracking backdrop, the specular overlay,
// the accessory portals and the frozen geometry (UiUi re-anchors the platter itself, see
// PointerContentEffect::anchorPlatterView). The platter keeps the values the content effect sets on them
// for inspection.
class PointerEffectPlatterView final : public View {
    public:
    // A frame of the preview's size, user interaction off, the tint disabled, and the content portal when
    // the preview's view is in a window.
    explicit PointerEffectPlatterView(const TargetedPreview &preview);

    ~PointerEffectPlatterView() override;

    // Views add subviews once shared: builds the content view.
    void setUp();

    const TargetedPreview &targetedPreview() const {
        return targetedPreview_;
    }

    // A preview of the same view replaces the current one and updates the content mask.
    void setTargetedPreview(const TargetedPreview &preview);

    // The content view: the portal of the preview's view, or null outside a window.
    const std::shared_ptr<View> &contentView() const {
        return contentView_;
    }

    void setShadowAlpha(double alpha) {
        shadowAlpha_ = alpha;
    }

    double shadowAlpha() const {
        return shadowAlpha_;
    }

    void setTintDisabled(bool disabled) {
        tintDisabled_ = disabled;
    }

    bool isTintDisabled() const {
        return tintDisabled_;
    }

    void setTintMode(int mode) {
        tintMode_ = mode;
    }

    int tintMode() const {
        return tintMode_;
    }

    void setTintViewScale(double scale) {
        tintViewScale_ = scale;
    }

    double tintViewScale() const {
        return tintViewScale_;
    }

    void setTintViewShape(std::optional<PointerShape> shape) {
        tintViewShape_ = std::move(shape);
    }

    const std::optional<PointerShape> &tintViewShape() const {
        return tintViewShape_;
    }

    void setPressed(bool pressed) {
        pressed_ = pressed;
    }

    bool isPressed() const {
        return pressed_;
    }

    void setUseSoftShadow(bool soft) {
        useSoftShadow_ = soft;
    }

    // UiUi design: suppresses the platter's content portal while an owning control's lifted selection
    // lens replays the same source hierarchy, preventing cross-portal source hiding and duplicate
    // content underneath the lens.
    void setPortalSuppressed(bool suppressed);

    bool isPortalSuppressed() const {
        return portalSuppressed_;
    }

    protected:
    // The content view is centred, or offset by the visible path's origin.
    void layoutSubviews() override;

    private:
    // A visible path offsets the content view by its origin and masks it with a shape view of the path;
    // otherwise the content view has no mask.
    void updateContentMask();

    TargetedPreview targetedPreview_;
    std::shared_ptr<View> contentView_;
    std::shared_ptr<ipr::PortalLayer> portal_;
    std::optional<PointerShape> tintViewShape_;
    double shadowAlpha_ = 0;
    double tintViewScale_ = 0;
    int tintMode_ = 0;
    bool tintDisabled_ = true;
    bool pressed_ = false;
    bool useSoftShadow_ = false;
    bool portalSuppressed_ = false;
};

} // namespace uiui::detail
