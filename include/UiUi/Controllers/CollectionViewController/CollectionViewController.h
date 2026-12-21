//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Controllers/ViewController.h"
#include "UiUi/Views/CollectionView/CollectionView.h"

namespace uiui {

class LongPressGestureRecognizer;

// A view controller whose view is a collection view, UICollectionViewController. The collection view is
// created with the controller's layout when the view loads and uses the controller as its data source and
// delegate; subclasses override the data source and delegate methods they need.
//
// UIKit's layout-to-layout navigation transitions (useLayoutToLayoutNavigationTransitions) are not
// provided. See CollectionView.md.
class CollectionViewController : public ViewController,
                                 public CollectionViewDataSource,
                                 public CollectionViewDelegate {
    public:
    explicit CollectionViewController(std::shared_ptr<CollectionViewLayout> layout);

    ~CollectionViewController() override;

    // Loads the view if needed.
    std::shared_ptr<CollectionView> collectionView();

    // Replaces the view with another collection view.
    void setCollectionView(std::shared_ptr<CollectionView> collectionView);

    // The collection view's layout once the view is loaded, the layout given at creation before.
    std::shared_ptr<CollectionViewLayout> collectionViewLayout() const;

    // Whether viewWillAppear deselects the selected items (YES by default).
    bool clearsSelectionOnViewWillAppear() const {
        return clearsSelectionOnViewWillAppear_;
    }

    void setClearsSelectionOnViewWillAppear(bool clears) {
        clearsSelectionOnViewWillAppear_ = clears;
    }

    // Whether a long press on an item moves it through the collection view's interactive movement (YES
    // by default). The data source decides which items move with canMoveItemAtIndexPath.
    bool installsStandardGestureForInteractiveMovement() const {
        return installsStandardGestureForInteractiveMovement_;
    }

    void setInstallsStandardGestureForInteractiveMovement(bool installs);

    // MARK: CollectionViewDataSource

    // No items by default; subclasses provide their content.
    size_t numberOfItemsInSection(CollectionView &collectionView, size_t section) override;

    std::shared_ptr<CollectionViewCell>
    cellForItemAtIndexPath(CollectionView &collectionView, const IndexPath &indexPath) override;

    protected:
    void loadView() override;

    void viewWillAppear(bool animated) override;

    private:
    void updateStandardGesture();

    void handleStandardGesture(GestureRecognizer &recognizer);

    std::shared_ptr<CollectionViewLayout> layout_;
    std::weak_ptr<CollectionView> collectionView_;
    std::shared_ptr<LongPressGestureRecognizer> reorderingGesture_;
    bool clearsSelectionOnViewWillAppear_ = true;
    bool installsStandardGestureForInteractiveMovement_ = true;
};

} // namespace uiui
