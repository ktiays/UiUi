//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Interactions/PointerInteraction/PointerShape.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace uiui {
namespace {
constexpr double freeformDefaultPointerCornerRadius = 8;
constexpr double freeformSlipFactorX = 0.25;
constexpr double freeformSlipFactorY = 0.1;

constexpr double beamMinLength = 24;
constexpr double beamMaxLength = 100;
constexpr double beamWidth = 3;
constexpr double beamSlipFactor = 1;

constexpr double epsilon = std::numeric_limits<double>::epsilon();
} // namespace

PointerShape::PointerShape()
    : defaultCornerRadius_(freeformDefaultPointerCornerRadius),
      inherentConstrainedSlip_{freeformSlipFactorX, freeformSlipFactorY} {}

PointerShape PointerShape::shapeWithPath(ipr::Path path) {
    PointerShape shape;
    shape.kind_ = Kind::Path;
    shape.path_ = std::move(path);
    return shape;
}

PointerShape PointerShape::shapeWithRoundedRect(ipr::Rect rect) {
    return shapeWithRoundedRect(rect, defaultCornerRadius);
}

PointerShape PointerShape::shapeWithRoundedRect(ipr::Rect rect, double cornerRadius) {
    PointerShape shape;
    shape.kind_ = Kind::RoundedRect;
    shape.rect_ = rect;
    shape.cornerRadius_ = cornerRadius;
    return shape;
}

PointerShape PointerShape::capsuleShapeWithRect(ipr::Rect rect) {
    return shapeWithRoundedRect(rect, std::min(rect.size.width, rect.size.height) * 0.5);
}

PointerShape PointerShape::beamWithPreferredLength(double length, Axis axis) {
    // An axis that is neither horizontal (1) nor vertical (2) becomes vertical.
    if (axis != Axis::Horizontal && axis != Axis::Vertical) {
        axis = Axis::Vertical;
    }
    const double clamped = std::max(beamMinLength, std::min(length, beamMaxLength));
    const double width = axis == Axis::Vertical ? beamWidth : clamped;
    const double height = axis == Axis::Vertical ? clamped : beamWidth;
    auto shape = shapeWithRoundedRect({0, 0, width, height}, std::min(width, height) * 0.5);
    shape.materialUsage_ = 2;
    shape.inherentConstrainedSlip_ = {beamSlipFactor, beamSlipFactor};
    shape.kind_ = axis == Axis::Horizontal ? Kind::HorizontalBeam : Kind::VerticalBeam;
    shape.beamLength_ = length;
    return shape;
}

ipr::Rect PointerShape::bounds() const {
    if (path_) {
        return path_->boundingBox().value_or(ipr::Rect{});
    }
    return rect_;
}

ipr::Size PointerShape::size() const {
    return bounds().size;
}

bool PointerShape::isEmpty() const {
    // -isElastic: UiUi has no elastic shapes (+_elasticRectShapePinnedAtPoint:).
    const auto box = bounds();
    return !(box.size.width > 0) || !(box.size.height > 0);
}

bool PointerShape::isCircle() const {
    if (isEmpty() || path_) {
        return false;
    }
    if (std::abs(rect_.size.width - rect_.size.height) > epsilon) {
        return false;
    }
    const double half = rect_.size.width * 0.5;
    const double radius = effectiveCornerRadius();
    return radius > half || std::abs(radius - half) <= epsilon;
}

double PointerShape::effectiveCornerRadius() const {
    double radius = cornerRadius_;
    if (radius < 0 || std::abs(defaultCornerRadius - radius) <= epsilon) {
        radius = defaultCornerRadius_;
    }
    const double limit = std::min(rect_.size.width, rect_.size.height) * 0.5;
    return std::max(0.0, std::min(radius, std::max(0.0, limit)));
}

bool PointerShape::operator==(const PointerShape &other) const {
    if (kind_ != other.kind_ || !(rect_ == other.rect_) || cornerRadius_ != other.cornerRadius_ ||
        defaultCornerRadius_ != other.defaultCornerRadius_ || beamLength_ != other.beamLength_ ||
        path_.has_value() != other.path_.has_value()) {
        return false;
    }
    return !path_ || path_->data() == other.path_->data();
}

} // namespace uiui
