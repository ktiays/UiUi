//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionView/CollectionViewLayoutAttributes.h"
#include "UiUi/Views/View/View.h"
#include <memory>
#include <optional>
#include <string>

namespace uiui {

class CollectionView;
class CollectionViewLayout;

namespace detail {
class OrthogonalScrollerSectionController;
}

// A view a collection view dequeues, positions from layout attributes and reuses,
// UICollectionReusableView. Supplementary and decoration views use it directly; cells use
// CollectionViewCell.
class CollectionReusableView : public View {
    public:
    CollectionReusableView();

    ~CollectionReusableView() override;

    // The identifier the view was registered and dequeued with; empty for a view the collection
    // view did not create.
    const std::string &reuseIdentifier() const {
        return reuseIdentifier_;
    }

    // Called before the view returns from a dequeue call, after it was enqueued for reuse.
    virtual void prepareForReuse();

    // Called after the collection view applies the attributes' center, bounds, alpha and transform,
    // for the properties a subclass of CollectionViewLayoutAttributes adds.
    virtual void applyLayoutAttributes(const CollectionViewLayoutAttributes &attributes);

    virtual void willTransitionFromLayout(
        const std::shared_ptr<CollectionViewLayout> &oldLayout,
        const std::shared_ptr<CollectionViewLayout> &newLayout
    );

    virtual void didTransitionFromLayout(
        const std::shared_ptr<CollectionViewLayout> &oldLayout,
        const std::shared_ptr<CollectionViewLayout> &newLayout
    );

    // Self-sizing. The layout proposes attributes; the view returns the attributes it prefers or the
    // proposal unchanged. UIKit fits the view with Auto Layout (systemLayoutSizeFittingSize with the
    // constrained axes at required priority); UiUi fits it with sizeThatFits, keeping the axes the
    // layout constrains at their proposed length. See CollectionView.md.
    virtual std::shared_ptr<CollectionViewLayoutAttributes> preferredLayoutAttributesFittingAttributes(
        const std::shared_ptr<CollectionViewLayoutAttributes> &attributes
    );

    // The attributes last applied by the collection view.
    const std::shared_ptr<CollectionViewLayoutAttributes> &layoutAttributes() const {
        return layoutAttributes_;
    }

    protected:
    // The collection view that dequeued the view, while it is displayed or queued for reuse.
    std::shared_ptr<CollectionView> collectionView() const {
        return collectionView_.lock();
    }

    // Whether the attributes' masking is applied to the view's own layer.
    virtual bool appliesLayoutAttributesMaskingToReusableView() const;

    private:
    friend class CollectionView;
    friend class CollectionViewLayout;
    friend class detail::OrthogonalScrollerSectionController;

    void setLayoutAttributes(const std::shared_ptr<CollectionViewLayoutAttributes> &attributes, bool force);

    void updateMaskingUsingAttributes(const CollectionViewLayoutAttributes *attributes);

    std::shared_ptr<CollectionViewLayoutAttributes> layoutAttributes_;
    std::weak_ptr<CollectionView> collectionView_;
    std::string reuseIdentifier_;
    std::string elementKind_;
    // The zIndex the collection view ordered the view with, while it is a controlled subview.
    std::optional<long> controlledZIndex_;
    // Running batch-update animations of the view (_addUpdateAnimation / _clearUpdateAnimation).
    size_t updateAnimationCount_ = 0;
    // The axes the layout fixes while the view sizes itself (_shouldConstrainWidth/Height).
    bool constrainsWidth_ = false;
    bool constrainsHeight_ = false;
    bool preferredAttributesValid_ = false;
    bool dequeued_ = false;
    bool hasBeenReused_ = false;
    bool beingReused_ = false;
    bool hiddenForReuse_ = false;
    // willDisplay was sent and didEndDisplaying was not (_hasNotifiedIsDisplaying).
    bool displayed_ = false;
    // The masking the attributes applied to the layer, so that attributes without it undo only
    // what they applied.
    bool appliedMasksToBounds_ = false;
    bool appliedCornerRadius_ = false;
};

} // namespace uiui
