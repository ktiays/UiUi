//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionView/IndexPath.h"
#include "UiUi/Views/View/CornerMask.h"
#include "Scene/Layer.h"
#include <memory>
#include <string>

namespace uiui {

struct ListLayoutAttributes;

enum class CollectionElementCategory { Cell, SupplementaryView, DecorationView };

// UICollectionElementKindSectionHeader and UICollectionElementKindSectionFooter.
inline const std::string CollectionElementKindSectionHeader = "CollectionElementKindSectionHeader";
inline const std::string CollectionElementKindSectionFooter = "CollectionElementKindSectionFooter";

// The geometry and appearance a layout assigns to one element, UICollectionViewLayoutAttributes.
// Layouts create, copy and hand out instances through shared pointers; the collection view copies
// the attributes it applies. Subclasses that add properties override copy() and isEqual(), and
// their layout returns the subclass from layoutAttributesClass-style factories.
class CollectionViewLayoutAttributes {
    public:
    // Factories for the three element categories. A subclass is created by naming it, as UIKit's
    // class methods create the receiving class: forCell<CustomAttributes>(indexPath).
    template <class Attributes = CollectionViewLayoutAttributes>
    static std::shared_ptr<Attributes> forCell(IndexPath indexPath) {
        auto attributes = std::make_shared<Attributes>();
        attributes->setRepresentedElement(CollectionElementCategory::Cell, {}, indexPath);
        return attributes;
    }

    template <class Attributes = CollectionViewLayoutAttributes>
    static std::shared_ptr<Attributes>
    forSupplementaryView(const std::string &elementKind, IndexPath indexPath) {
        auto attributes = std::make_shared<Attributes>();
        attributes->setRepresentedElement(
            CollectionElementCategory::SupplementaryView, elementKind, indexPath
        );
        return attributes;
    }

    template <class Attributes = CollectionViewLayoutAttributes>
    static std::shared_ptr<Attributes>
    forDecorationView(const std::string &elementKind, IndexPath indexPath) {
        auto attributes = std::make_shared<Attributes>();
        attributes->setRepresentedElement(CollectionElementCategory::DecorationView, elementKind, indexPath);
        return attributes;
    }

    CollectionViewLayoutAttributes() = default;

    virtual ~CollectionViewLayoutAttributes() = default;

    // A copy of the receiver with the same dynamic type.
    virtual std::shared_ptr<CollectionViewLayoutAttributes> copy() const;

    // Index path, then the properties the collection view applies: center and size within FLT_EPSILON,
    // transform, zIndex, hidden, alpha, masking and element kind.
    virtual bool isEqual(const CollectionViewLayoutAttributes &other) const;

    // The frame of the transformed element. With a nonidentity transform it is the bounding box of
    // the transformed bounds around the center, recomputed after the next geometry change.
    ipr::Rect frame() const;

    // Sets the center and the size; UIKit rejects infinite, null and nonfinite frames.
    void setFrame(ipr::Rect frame);

    ipr::Point center() const {
        return center_;
    }

    void setCenter(ipr::Point center);

    ipr::Size size() const {
        return size_;
    }

    void setSize(ipr::Size size);

    // Always has a zero origin.
    ipr::Rect bounds() const {
        return {0, 0, size_.width, size_.height};
    }

    void setBounds(ipr::Rect bounds);

    const ipr::Transform3D &transform3D() const {
        return transform_;
    }

    void setTransform3D(const ipr::Transform3D &transform);

    double alpha() const {
        return alpha_;
    }

    void setAlpha(double alpha) {
        alpha_ = alpha;
    }

    // Elements with larger values are ordered above elements with smaller values. Elements with
    // equal values keep an undefined order.
    long zIndex() const {
        return zIndex_;
    }

    void setZIndex(long zIndex) {
        zIndex_ = zIndex;
    }

    bool isHidden() const {
        return hidden_;
    }

    void setHidden(bool hidden) {
        hidden_ = hidden;
    }

    bool masksToBounds() const {
        return masksToBounds_;
    }

    void setMasksToBounds(bool masks) {
        masksToBounds_ = masks;
    }

    CornerMask maskedCorners() const {
        return maskedCorners_;
    }

    void setMaskedCorners(CornerMask corners) {
        maskedCorners_ = corners;
    }

    double cornerRadius() const {
        return cornerRadius_;
    }

    void setCornerRadius(double radius) {
        cornerRadius_ = radius;
    }

    // The list information a list section attaches; null outside lists.
    const std::shared_ptr<const ListLayoutAttributes> &listAttributes() const {
        return listAttributes_;
    }

    void setListAttributes(std::shared_ptr<const ListLayoutAttributes> attributes) {
        listAttributes_ = std::move(attributes);
    }

    const IndexPath &indexPath() const {
        return indexPath_;
    }

    void setIndexPath(IndexPath indexPath) {
        indexPath_ = indexPath;
    }

    CollectionElementCategory representedElementCategory() const {
        return category_;
    }

    // Empty for cells.
    const std::string &representedElementKind() const {
        return elementKind_;
    }

    // Subclasses implement copy() with their copy constructor.
    CollectionViewLayoutAttributes(const CollectionViewLayoutAttributes &) = default;

    CollectionViewLayoutAttributes &operator=(const CollectionViewLayoutAttributes &) = default;

    void
    setRepresentedElement(CollectionElementCategory category, std::string elementKind, IndexPath indexPath);

    private:
    IndexPath indexPath_;
    CollectionElementCategory category_ = CollectionElementCategory::Cell;
    std::string elementKind_;
    std::shared_ptr<const ListLayoutAttributes> listAttributes_;
    ipr::Point center_;
    ipr::Size size_;
    ipr::Transform3D transform_;
    double alpha_ = 1;
    long zIndex_ = 0;
    bool hidden_ = false;
    bool masksToBounds_ = false;
    // A new UICollectionViewLayoutAttributes has all four corner bits clear.
    CornerMask maskedCorners_ = CornerMask::None;
    double cornerRadius_ = 0;
    // UIKit caches the frame and resets it to CGRectNull when the transform or size changes.
    mutable ipr::Rect frame_;
    mutable bool frameValid_ = true;
};

} // namespace uiui
