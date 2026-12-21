//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Controllers/CollectionViewController/CollectionViewController.h"
#include "UiUi/Gestures/LongPressGestureRecognizer/LongPressGestureRecognizer.h"
#include <stdexcept>

namespace uiui {

CollectionViewController::CollectionViewController(std::shared_ptr<CollectionViewLayout> layout)
    : layout_(std::move(layout)) {
    if (!layout_) {
        throw std::invalid_argument(
            "CollectionViewController must be initialized with a non-null layout parameter"
        );
    }
}

CollectionViewController::~CollectionViewController() = default;

std::shared_ptr<CollectionView> CollectionViewController::collectionView() {
    if (auto loaded = collectionView_.lock()) {
        return loaded;
    }
    return std::dynamic_pointer_cast<CollectionView>(view());
}

void CollectionViewController::setCollectionView(std::shared_ptr<CollectionView> collectionView) {
    if (auto previous = collectionView_.lock(); previous && reorderingGesture_) {
        previous->removeGestureRecognizer(reorderingGesture_);
    }
    collectionView_ = collectionView;
    setView(collectionView);
    updateStandardGesture();
}

std::shared_ptr<CollectionViewLayout> CollectionViewController::collectionViewLayout() const {
    if (auto loaded = collectionView_.lock()) {
        return loaded->collectionViewLayout();
    }
    return layout_;
}

void CollectionViewController::loadView() {
    // A collection view with the controller's layout, the controller as its data source and delegate.
    auto collectionView = std::make_shared<CollectionView>(layout_);
    const auto self = std::static_pointer_cast<CollectionViewController>(shared_from_this());
    collectionView->setDataSource(self);
    collectionView->setDelegate(self);
    collectionView_ = collectionView;
    setView(collectionView);
    updateStandardGesture();
}

void CollectionViewController::viewWillAppear(bool animated) {
    // The selection is cleared as the view comes back.
    ViewController::viewWillAppear(animated);
    const auto collectionView = collectionView_.lock();
    if (!collectionView || !clearsSelectionOnViewWillAppear_) {
        return;
    }
    for (const auto &indexPath : collectionView->indexPathsForSelectedItems()) {
        collectionView->deselectItemAtIndexPath(indexPath, animated);
    }
}

void CollectionViewController::setInstallsStandardGestureForInteractiveMovement(bool installs) {
    if (installsStandardGestureForInteractiveMovement_ == installs) {
        return;
    }
    installsStandardGestureForInteractiveMovement_ = installs;
    updateStandardGesture();
}

void CollectionViewController::updateStandardGesture() {
    const auto collectionView = collectionView_.lock();
    if (!collectionView) {
        return;
    }
    if (!installsStandardGestureForInteractiveMovement_) {
        if (reorderingGesture_) {
            collectionView->removeGestureRecognizer(reorderingGesture_);
            reorderingGesture_.reset();
        }
        return;
    }
    if (reorderingGesture_) {
        return;
    }
    // A long press that drives interactive movement.
    reorderingGesture_ = std::make_shared<LongPressGestureRecognizer>();
    reorderingGesture_->addTarget(
        std::static_pointer_cast<CollectionViewController>(shared_from_this()),
        &CollectionViewController::handleStandardGesture
    );
    // It begins only over an item the data source lets move, so an ordinary press and hold keeps the item
    // highlighted.
    const std::weak_ptr<CollectionView> weakView = collectionView;
    const std::weak_ptr<LongPressGestureRecognizer> weakGesture = reorderingGesture_;
    reorderingGesture_->setShouldBegin([weakView, weakGesture] {
        const auto view = weakView.lock();
        const auto gesture = weakGesture.lock();
        const auto source = view ? view->dataSource() : nullptr;
        if (!gesture || !source) {
            return false;
        }
        const auto location = gesture->locationInView(view);
        const auto indexPath = location ? view->indexPathForItemAtPoint(*location) : std::nullopt;
        return indexPath && source->canMoveItemAtIndexPath(*view, *indexPath);
    });
    collectionView->addGestureRecognizer(reorderingGesture_);
}

void CollectionViewController::handleStandardGesture(GestureRecognizer &recognizer) {
    const auto collectionView = collectionView_.lock();
    if (!collectionView) {
        return;
    }
    const auto location = recognizer.locationInView(collectionView);
    switch (recognizer.state()) {
        case GestureState::Began: {
            const auto indexPath =
                location ? collectionView->indexPathForItemAtPoint(*location) : std::nullopt;
            if (!indexPath || !collectionView->beginInteractiveMovementForItemAtIndexPath(*indexPath)) {
                recognizer.setEnabled(false);
                recognizer.setEnabled(true);
            }
            break;
        }
        case GestureState::Changed:
            if (location) {
                collectionView->updateInteractiveMovementTargetPosition(*location);
            }
            break;
        case GestureState::Ended:
            collectionView->endInteractiveMovement();
            break;
        case GestureState::Cancelled:
        case GestureState::Failed:
            collectionView->cancelInteractiveMovement();
            break;
        case GestureState::Possible:
            break;
    }
}

size_t CollectionViewController::numberOfItemsInSection(CollectionView &, size_t) {
    return 0;
}

std::shared_ptr<CollectionViewCell>
CollectionViewController::cellForItemAtIndexPath(CollectionView &, const IndexPath &) {
    throw std::logic_error("CollectionViewController subclasses must provide cells for their items");
}

} // namespace uiui
