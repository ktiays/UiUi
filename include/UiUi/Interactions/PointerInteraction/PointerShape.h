//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/View/Axis.h"
#include "Path/Path.h"
#include "Scene/Layer.h"
#include <limits>
#include <memory>
#include <optional>

namespace uiui {

// UIPointerShape: the shape the pointer takes. A rounded rectangle, a path, or a vertical or horizontal
// beam (the text pointer). UIKit's Swift UIPointerShape enum maps onto these factories.
class PointerShape {
    public:
    enum class Kind { RoundedRect = 0, Path = 1, VerticalBeam = 2, HorizontalBeam = 3 };

    // UIPointerShapeDefaultCornerRadius: DBL_MIN, the corner radius +shapeWithRoundedRect: passes;
    // -effectiveCornerRadius replaces it with the default corner radius.
    static constexpr double defaultCornerRadius = std::numeric_limits<double>::min();

    // Default rounded-rect shape using freeform pointer settings for slip and corner radius.
    PointerShape();

    // Custom path shape in the coordinates of the preview container (effect style) or region view (shape style).
    static PointerShape shapeWithPath(ipr::Path path);

    // The default corner radius.
    static PointerShape shapeWithRoundedRect(ipr::Rect rect);

    static PointerShape shapeWithRoundedRect(ipr::Rect rect, double cornerRadius);

    static PointerShape capsuleShapeWithRect(ipr::Rect rect);

    // Text beam shape along `axis` (non-horizontal defaults to vertical). Clamps length to [24, 100],
    // uses a 3-point width with capsule corners, full slip (1, 1), and centers the beam on its origin.
    static PointerShape beamWithPreferredLength(double length, Axis axis);

    Kind kind() const {
        return kind_;
    }

    const std::optional<ipr::Path> &path() const {
        return path_;
    }

    ipr::Rect rect() const {
        return rect_;
    }

    double cornerRadius() const {
        return cornerRadius_;
    }

    void setCornerRadius(double radius) {
        cornerRadius_ = radius;
    }

    double defaultCornerRadiusValue() const {
        return defaultCornerRadius_;
    }

    // +styleWithEffect:shape: sets the effect's default pointer corner radius.
    void setDefaultCornerRadius(double radius) {
        defaultCornerRadius_ = radius;
    }

    // The preferred length a beam was made with.
    double beamLength() const {
        return beamLength_;
    }

    unsigned materialUsage() const {
        return materialUsage_;
    }

    ipr::Point inherentConstrainedSlip() const {
        return inherentConstrainedSlip_;
    }

    // The path's bounds size, else the rectangle's size.
    ipr::Size size() const;

    // The path's bounds, else the rectangle, is empty.
    bool isEmpty() const;

    // A non-empty square rectangle (no path) whose effective corner radius reaches half its side.
    bool isCircle() const;

    // A negative radius, or the default-radius sentinel, takes the default corner radius; the radius is
    // then clamped for the rectangle.
    double effectiveCornerRadius() const;

    // The shape's bounds: the path's bounds, else the rectangle.
    ipr::Rect bounds() const;

    bool operator==(const PointerShape &other) const;

    private:
    Kind kind_ = Kind::RoundedRect;
    std::optional<ipr::Path> path_;
    ipr::Rect rect_;
    double cornerRadius_ = 0;
    double defaultCornerRadius_ = 0;
    double beamLength_ = 0;
    unsigned materialUsage_ = 1;
    ipr::Point inherentConstrainedSlip_;
};

} // namespace uiui
