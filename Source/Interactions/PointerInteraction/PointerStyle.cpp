//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Interactions/PointerInteraction/PointerStyle.h"
#include "Source/Interactions/PointerInteraction/Internal/PointerGeometry.h"
#include "UiUi/Views/View/View.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace uiui {
namespace {
using namespace detail::pointerInteraction;

std::optional<ipr::Path>
pathConvertedToPreviewContainerSpace(const TargetedPreview &preview, ipr::Path path) {
    const auto view = preview.view();
    const auto container = preview.container();
    if (!view || !container) {
        return std::nullopt;
    }
    const auto origin = convertPoint(*view, {0, 0}, container);
    const auto unitX = convertPoint(*view, {1, 0}, container);
    const auto unitY = convertPoint(*view, {0, 1}, container);
    if (!origin || !unitX || !unitY) {
        return std::nullopt;
    }
    path.applyTransform(
        unitX->x - origin->x,
        unitX->y - origin->y,
        unitY->x - origin->x,
        unitY->y - origin->y,
        origin->x,
        origin->y
    );
    return path;
}

bool isOpaque(const Color &color, const TraitCollection &traits) {
    return color.components(traits).alpha >= 1;
}
} // namespace

const PointerEffectSizeRuleSettings &PointerStyle::sizeRuleSettings() {
    static const PointerEffectSizeRuleSettings settings{};
    return settings;
}

std::shared_ptr<PointerEffect> PointerStyle::resolveEffectBySize(
    const std::shared_ptr<PointerEffect> &effect, ipr::Size size, bool &determinesScaleAutomatically
) {
    determinesScaleAutomatically = false;
    const auto &rules = sizeRuleSettings();
    // The thresholds an explicit (non-automatic) effect is held to are larger by the multiplier.
    const bool automatic = effect->kind() == PointerEffect::Kind::Automatic;
    const double multiplier = rules.explicitRequestMultiplier;
    const double width = size.width;
    const double height = size.height;
    const double narrowMinor = rules.narrowAspectRuleMinorDimensionThreshold;
    const double narrowMajor = automatic ? rules.narrowAspectRuleMajorDimensionThreshold
                                         : multiplier * rules.narrowAspectRuleMajorDimensionThreshold;
    const double pointerMinor = rules.pointerSizeRuleMinorDimensionThreshold;
    const double pointerMajor = automatic ? rules.pointerSizeRuleMajorDimensionThreshold
                                          : multiplier * rules.pointerSizeRuleMajorDimensionThreshold;
    const double generic =
        automatic ? rules.genericSizeRuleThreshold : multiplier * rules.genericSizeRuleThreshold;
    bool large = false;
    if (!(width <= narrowMinor && height <= narrowMajor)) {
        large = std::max(width, height) > generic;
        if (height <= narrowMinor && width <= narrowMajor) {
            large = false;
        }
    }
    const bool pointerSized =
        !((width > pointerMinor || height > pointerMajor) && (height > pointerMinor || width > pointerMajor));
    if (!pointerSized && large) {
        auto hover = PointerHoverEffect::effectWithPreview(effect->preview());
        hover->setPrefersShadow((effect->options() & pointerStyleOption::Shadow) != 0);
        hover->setTintViewTakesOnPointerShape(true);
        determinesScaleAutomatically = (effect->options() & pointerStyleOption::ScalesContent) == 0;
        return hover;
    }
    if (!automatic) {
        return effect;
    }
    const auto &preview = effect->preview();
    if (!preview.parameters().visiblePath) {
        const auto view = preview.view();
        if (view && isOpaque(view->backgroundColor(), view->traitCollection())) {
            return PointerLiftEffect::effectWithPreview(preview);
        }
    }
    return PointerHighlightEffect::effectWithPreview(preview);
}

PointerStyle
PointerStyle::styleWithEffect(std::shared_ptr<PointerEffect> effect, std::optional<PointerShape> shape) {
    if (!effect) {
        throw std::invalid_argument("A pointer effect style needs an effect");
    }
    auto resolved = effect;
    bool automaticScale = false;
    if (effect->allowsSanitization() && (effect->options() & pointerStyleOption::ResolvesBySize) != 0) {
        const auto &preview = effect->preview();
        const auto size = preview.sizeRespectingTransforms(shape ? shape->size() : preview.size());
        resolved = resolveEffectBySize(effect, size, automaticScale);
    }
    PointerStyle style;
    style.type_ = PointerStyleType::Effect;
    style.pointerEffect_ = resolved;
    style.options_ = resolved->options();
    style.constrainedAxes_ = resolved->constrainedAxes();
    style.determineScaleAutomatically_ = automaticScale;
    if (!shape) {
        const auto &preview = resolved->preview();
        std::optional<PointerShape> derived;
        // A text preview's shape (_previewMode 1) is not built: UiUi has no text previews.
        if (preview.parameters().visiblePath) {
            if (auto path =
                    pathConvertedToPreviewContainerSpace(preview, *preview.parameters().visiblePath)) {
                derived = PointerShape::shapeWithPath(std::move(*path));
            }
        }
        if (!derived) {
            const auto view = preview.view();
            const double viewRadius = view ? view->layer()->cornerRadius() : 0;
            const double radius = std::max(viewRadius, resolved->settings().defaultPointerCornerRadius);
            const auto bounds = view ? view->bounds() : ipr::Rect{};
            derived = PointerShape::shapeWithRoundedRect(
                rectCenteredAboutPoint(bounds.size, preview.target().center), radius
            );
        }
        style.pointerShape_ = std::move(derived);
        style.options_ |= (style.options_ & pointerStyleOption::SystemPointer) != 0
                              ? pointerStyleOption::SystemShape
                              : pointerStyleOption::ShapeScalesWithContent;
        return style;
    }
    style.pointerShape_ = std::move(shape);
    style.pointerShape_->setDefaultCornerRadius(resolved->settings().defaultPointerCornerRadius);
    return style;
}

PointerStyle PointerStyle::styleWithShape(PointerShape shape, Axis constrainedAxes) {
    PointerStyle style;
    style.type_ = PointerStyleType::Shape;
    style.pointerShape_ = std::move(shape);
    style.options_ = pointerStyleOption::SystemPointer;
    style.constrainedAxes_ = constrainedAxes;
    return style;
}

PointerStyle PointerStyle::hiddenPointerStyle() {
    return PointerStyle{};
}

PointerStyle PointerStyle::systemPointerStyle() {
    PointerStyle style;
    style.type_ = PointerStyleType::Shape;
    style.options_ = pointerStyleOption::SystemPointer | pointerStyleOption::SystemShape;
    return style;
}

double PointerStyle::contentScale() const {
    if ((options_ & pointerStyleOption::ScalesContent) == 0 || !pointerEffect_) {
        return 1;
    }
    const auto &preview = pointerEffect_->preview();
    ipr::Size measured;
    if (pointerMergesWithContent() || (options_ & pointerStyleOption::SystemPointer) != 0 || !pointerShape_) {
        measured = preview.size();
    } else {
        measured = pointerShape_->size();
    }
    const auto transformed = preview.sizeRespectingTransforms(measured);
    const double side = std::max(transformed.width, transformed.height);
    if (!(side > 0)) {
        return 1;
    }
    double scale = (side + pointerEffect_->settings().scaleUpPoints) / side;
    if (determineScaleAutomatically_) {
        const auto size = preview.size();
        const auto &target = preview.target();
        const double width = size.height * target.c + size.width * target.a;
        const double height = size.height * target.d + size.width * target.b;
        const auto container = preview.container();
        const ipr::Size containerSize = container ? container->bounds().size : ipr::Size{};
        double limit = INFINITY;
        if (width != 0) {
            limit = std::min(limit, containerSize.width / width);
        }
        if (height != 0) {
            limit = std::min(limit, containerSize.height / height);
        }
        scale = std::max(std::min(scale, limit), 1.0);
    }
    return scale;
}

bool PointerStyle::operator==(const PointerStyle &other) const {
    if (type_ != other.type_ || options_ != other.options_ || constrainedAxes_ != other.constrainedAxes_ ||
        determineScaleAutomatically_ != other.determineScaleAutomatically_ ||
        pointerShape_ != other.pointerShape_) {
        return false;
    }
    if (static_cast<bool>(pointerEffect_) != static_cast<bool>(other.pointerEffect_)) {
        return false;
    }
    return !pointerEffect_ || pointerEffect_->isEqual(*other.pointerEffect_);
}

} // namespace uiui
