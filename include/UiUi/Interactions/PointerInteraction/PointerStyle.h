//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Interactions/PointerInteraction/PointerEffect.h"
#include "UiUi/Interactions/PointerInteraction/PointerShape.h"
#include <memory>
#include <optional>

namespace uiui {

// Hidden, content effect, or standalone pointer shape.
enum class PointerStyleType { Hidden = 0, Effect = 1, Shape = 2 };

struct PointerEffectSizeRuleSettings {
    double explicitRequestMultiplier = 1.4;
    double genericSizeRuleThreshold = 125;
    double narrowAspectRuleMinorDimensionThreshold = 50;
    double narrowAspectRuleMajorDimensionThreshold = 180;
    double pointerSizeRuleMinorDimensionThreshold = 19;
    double pointerSizeRuleMajorDimensionThreshold = 320;
};

// UIPointerStyle: what the pointer does over a region: an effect on a view's content with the pointer's
// shape, a pointer shape alone, or a hidden pointer.
class PointerStyle {
    public:
    static PointerStyle
    styleWithEffect(std::shared_ptr<PointerEffect> effect, std::optional<PointerShape> shape = {});

    static PointerStyle styleWithShape(PointerShape shape, Axis constrainedAxes = Axis::Neither);

    static PointerStyle hiddenPointerStyle();

    static PointerStyle systemPointerStyle();

    // Resolves a `PointerEffect` with `pointerStyleOption::ResolvesBySize` given its transformed size.
    // A size exceeding the generic threshold on its larger side (125, or 175 for an explicit highlight or
    // lift effect), unless narrow (at most 50 on one side and 180, or 252 when explicit, on the other)
    // and not pointer-sized (at most 19 on one side and 320, or 448 when explicit, on the other), becomes
    // a hover effect preserving `Shadow`, adopting the pointer shape for its tint, and determining scale
    // automatically when `ScalesContent` is not set. Otherwise an explicit effect is kept; an automatic
    // effect becomes a lift effect when the preview has no visible path and its view has an opaque
    // background color, or a highlight effect otherwise.
    static std::shared_ptr<PointerEffect> resolveEffectBySize(
        const std::shared_ptr<PointerEffect> &effect, ipr::Size size, bool &determinesScaleAutomatically
    );

    static const PointerEffectSizeRuleSettings &sizeRuleSettings();

    PointerStyleType type() const {
        return type_;
    }

    uint64_t options() const {
        return options_;
    }

    void setOptions(uint64_t options) {
        options_ = options;
    }

    Axis constrainedAxes() const {
        return constrainedAxes_;
    }

    const std::shared_ptr<PointerEffect> &pointerEffect() const {
        return pointerEffect_;
    }

    const std::optional<PointerShape> &pointerShape() const {
        return pointerShape_;
    }

    const TargetedPreview *targetedPreview() const {
        return pointerEffect_ ? &pointerEffect_->preview() : nullptr;
    }

    bool determinesScaleAutomatically() const {
        return determineScaleAutomatically_;
    }

    // Returns 1 unless `pointerStyleOption::ScalesContent` is set. Otherwise grows the larger side of
    // the preview's size (when `MergesWithContent` or `SystemPointer` is set) or the shape's size,
    // mapped through the preview's transform, by the effect's scale-up points: `(side + points) / side`.
    // Automatic scale is clamped to the container width divided by the preview's transformed width and
    // height, and to at least 1.
    double contentScale() const;

    // Whether an effect or shape style replaces the system pointer and underlaps content.
    bool pointerUnderlapsContent() const {
        return type_ != PointerStyleType::Hidden && (options_ & pointerStyleOption::SystemPointer) == 0;
    }

    bool pointerMergesWithContent() const {
        return (options_ & pointerStyleOption::MergesWithContent) != 0;
    }

    bool operator==(const PointerStyle &other) const;

    private:
    PointerStyleType type_ = PointerStyleType::Hidden;
    uint64_t options_ = 0;
    Axis constrainedAxes_ = Axis::Neither;
    std::shared_ptr<PointerEffect> pointerEffect_;
    std::optional<PointerShape> pointerShape_;
    bool determineScaleAutomatically_ = false;
};

} // namespace uiui
