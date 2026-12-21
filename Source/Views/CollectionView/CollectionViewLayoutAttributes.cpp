//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/CollectionView/CollectionViewLayoutAttributes.h"
#include "UiUi/Views/CollectionViewList/ListLayoutAttributes.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace uiui {
namespace {

constexpr double geometryEpsilon = std::numeric_limits<float>::epsilon();

bool finite(ipr::Point point) {
    return std::isfinite(point.x) && std::isfinite(point.y);
}

bool finite(const ipr::Transform3D &transform) {
    return transform.isFinite();
}

ipr::Point apply(const ipr::Transform3D &transform, ipr::Point point) {
    const double x = point.x * transform.m11 + point.y * transform.m21 + transform.m41;
    const double y = point.x * transform.m12 + point.y * transform.m22 + transform.m42;
    const double w = point.x * transform.m14 + point.y * transform.m24 + transform.m44;
    if (w != 0 && w != 1) {
        return {x / w, y / w};
    }
    return {x, y};
}

} // namespace

std::shared_ptr<CollectionViewLayoutAttributes> CollectionViewLayoutAttributes::copy() const {
    return std::make_shared<CollectionViewLayoutAttributes>(*this);
}

void CollectionViewLayoutAttributes::setRepresentedElement(
    CollectionElementCategory category, std::string elementKind, IndexPath indexPath
) {
    category_ = category;
    elementKind_ = std::move(elementKind);
    indexPath_ = indexPath;
}

bool CollectionViewLayoutAttributes::isEqual(const CollectionViewLayoutAttributes &other) const {
    if (this == &other) {
        return true;
    }
    if (indexPath_ != other.indexPath_ || category_ != other.category_) {
        return false;
    }
    if (bool(listAttributes_) != bool(other.listAttributes_) ||
        (listAttributes_ && !(*listAttributes_ == *other.listAttributes_))) {
        return false;
    }
    const bool concealed = alpha_ == 0 || hidden_;
    const bool otherConcealed = other.alpha_ == 0 || other.hidden_;
    if (concealed != otherConcealed) {
        return false;
    }
    if (std::abs(center_.x - other.center_.x) >= geometryEpsilon ||
        std::abs(center_.y - other.center_.y) >= geometryEpsilon ||
        std::abs(size_.width - other.size_.width) >= geometryEpsilon ||
        std::abs(size_.height - other.size_.height) >= geometryEpsilon) {
        return false;
    }
    // Also compare masking, masked corners, and corner radius.
    return transform_ == other.transform_ && zIndex_ == other.zIndex_ && hidden_ == other.hidden_ &&
           alpha_ == other.alpha_ && masksToBounds_ == other.masksToBounds_ &&
           maskedCorners_ == other.maskedCorners_ && cornerRadius_ == other.cornerRadius_ &&
           elementKind_ == other.elementKind_;
}

ipr::Rect CollectionViewLayoutAttributes::frame() const {
    if (frameValid_) {
        return frame_;
    }
    const double halfWidth = size_.width * 0.5;
    const double halfHeight = size_.height * 0.5;
    const ipr::Point corners[] = {
        apply(transform_, {-halfWidth, -halfHeight}),
        apply(transform_, {halfWidth, -halfHeight}),
        apply(transform_, {-halfWidth, halfHeight}),
        apply(transform_, {halfWidth, halfHeight}),
    };
    double minimumX = corners[0].x;
    double maximumX = corners[0].x;
    double minimumY = corners[0].y;
    double maximumY = corners[0].y;
    for (const auto &corner : corners) {
        minimumX = std::min(minimumX, corner.x);
        maximumX = std::max(maximumX, corner.x);
        minimumY = std::min(minimumY, corner.y);
        maximumY = std::max(maximumY, corner.y);
    }
    frame_ = {center_.x + minimumX, center_.y + minimumY, maximumX - minimumX, maximumY - minimumY};
    frameValid_ = true;
    return frame_;
}

void CollectionViewLayoutAttributes::setFrame(ipr::Rect frame) {
    if (!finite(frame.origin) || !std::isfinite(frame.size.width) || !std::isfinite(frame.size.height)) {
        throw std::invalid_argument("CollectionViewLayoutAttributes::setFrame requires finite members");
    }
    setSize(frame.size);
    setCenter({frame.origin.x + frame.size.width * 0.5, frame.origin.y + frame.size.height * 0.5});
    if (transform_ == ipr::Transform3D{}) {
        frame_ = frame;
        frameValid_ = true;
    } else {
        frameValid_ = false;
    }
}

void CollectionViewLayoutAttributes::setCenter(ipr::Point center) {
    if (!finite(center)) {
        throw std::invalid_argument("CollectionViewLayoutAttributes::setCenter requires finite coordinates");
    }
    if (center == center_) {
        return;
    }
    if (frameValid_) {
        frame_.origin.x += center.x - center_.x;
        frame_.origin.y += center.y - center_.y;
    }
    center_ = center;
}

void CollectionViewLayoutAttributes::setSize(ipr::Size size) {
    if (!std::isfinite(size.width) || !std::isfinite(size.height)) {
        throw std::invalid_argument("CollectionViewLayoutAttributes::setSize requires finite dimensions");
    }
    if (size == size_) {
        return;
    }
    size_ = size;
    frameValid_ = false;
}

void CollectionViewLayoutAttributes::setBounds(ipr::Rect bounds) {
    if (bounds.origin.x != 0 || bounds.origin.y != 0) {
        throw std::invalid_argument("CollectionViewLayoutAttributes bounds must be set with a (0,0) origin");
    }
    setSize(bounds.size);
}

void CollectionViewLayoutAttributes::setTransform3D(const ipr::Transform3D &transform) {
    if (!finite(transform)) {
        throw std::invalid_argument(
            "CollectionViewLayoutAttributes::setTransform3D requires that all members in the transform "
            "matrix are finite numbers"
        );
    }
    if (transform == transform_) {
        return;
    }
    transform_ = transform;
    frameValid_ = false;
}

} // namespace uiui
