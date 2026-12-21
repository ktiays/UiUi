//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/View/View.h"
#include <optional>
#include <string>

namespace ipr {
class BackdropLayer;
} // namespace ipr

namespace uiui {
// A backdrop layer that fills the view. Views in one capture group share the capture taken at the group's
// first view in drawing order, so a later member shows the backdrop as it was there, not what was drawn in
// between. The navigation transition uses one to capture what lies behind its container and a second one
// to show that capture on the top card.
class VisualEffectBackdropView final : public View {
    public:
    // 0 draws nothing, 1 only captures for its group, 2 draws the capture.
    enum class RenderMode { Disabled, CaptureOnly, Default };

    VisualEffectBackdropView();

    RenderMode renderMode() const {
        return renderMode_;
    }

    // The backdrop layer is enabled unless the mode is Disabled, and capture-only in CaptureOnly.
    void setRenderMode(RenderMode mode);

    const std::optional<std::string> &captureGroup() const {
        return captureGroup_;
    }

    // The group's name becomes the backdrop layer's group name.
    void setCaptureGroup(std::optional<std::string> name);

    protected:
    void layoutSubviews() override;

    private:
    std::shared_ptr<ipr::BackdropLayer> backdropLayer_;
    std::optional<std::string> captureGroup_;
    RenderMode renderMode_ = RenderMode::Default;
};
} // namespace uiui
