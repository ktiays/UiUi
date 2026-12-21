//
//  Created by ktiays on 2026/12/5.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Interactions/Interaction.h"
#include "UiUi/Traits/TraitCollection.h"
#include "UiUi/Menus/SwipeActionsConfiguration/SwipeActionsConfiguration.h"
#include "UiUi/Views/CollectionView/IndexPath.h"

namespace uiui {
class CollectionViewCell;
class PanGestureRecognizer;

namespace detail::list {
class SwipeActionButtonView;
class SwipeDismissalGestureRecognizer;

class SwipeActionController final : public Interaction {
    public:
    using Provider = std::function<std::optional<SwipeActionsConfiguration>(IndexPath, bool leading)>;

    explicit SwipeActionController(Provider provider);

    void willMoveToView(const std::shared_ptr<View> &destination) override;

    void didMoveToView(const std::shared_ptr<View> &destination) override;

    void reset();

    void updateLayout();

    std::shared_ptr<CollectionViewCell> cell() const {
        return cell_.lock();
    }

    protected:
    bool advanceAnimations(double timestamp) override;

    private:
    bool shouldBegin();

    void handlePan();

    void dismiss();

    void
    showActions(const std::shared_ptr<CollectionViewCell> &cell, SwipeActionsConfiguration configuration);

    void performAction(size_t index);

    void moveTo(double offset, bool tracking, double releaseVelocity = 0);

    double openDistance() const;

    double confirmationDistance() const;

    Provider provider_;
    std::shared_ptr<PanGestureRecognizer> pan_;
    std::shared_ptr<SwipeDismissalGestureRecognizer> dismissal_;
    std::optional<SwipeActionsConfiguration> incoming_;
    std::weak_ptr<CollectionViewCell> candidate_;
    std::weak_ptr<CollectionViewCell> cell_;
    SwipeActionsConfiguration configuration_;
    std::shared_ptr<ipr::Layer> mask_;
    std::shared_ptr<ipr::Layer> previousMask_;
    std::shared_ptr<View> decoration_;
    std::shared_ptr<View> pull_;
    std::shared_ptr<View> container_;
    std::vector<std::shared_ptr<SwipeActionButtonView>> buttons_;
    ipr::Size buttonRowSize_;
    std::optional<TraitCollection> buttonTraits_;
    double direction_ = 1;
    double startOffset_ = 0;
    double confirmationAdjustment_ = 0;
    double offset_ = 0;
    double target_ = 0;
    double velocity_ = 0;
    std::optional<double> lastTimestamp_;
    bool tracking_ = false;
    bool confirms_ = false;
    bool performing_ = false;
};
} // namespace detail::list
} // namespace uiui
