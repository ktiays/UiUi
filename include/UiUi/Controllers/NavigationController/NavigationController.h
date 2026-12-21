//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Controllers/ViewController.h"
#include "UiUi/Controllers/Transition/AnimatedTransitioning.h"
#include "UiUi/Views/NavigationBar/NavigationBar.h"
#include "UiUi/Gestures/ScreenEdgePanGestureRecognizer/ScreenEdgePanGestureRecognizer.h"

namespace uiui::detail::navigationController {
class LargeTitleView;
class LargeTitleScrollObserver;
} // namespace uiui::detail::navigationController

namespace uiui {
class ScrollView;
class NavigationController;
class NavigationInteractionController;

class NavigationControllerDelegate {
    public:
    virtual ~NavigationControllerDelegate() = default;

    virtual std::shared_ptr<AnimatedTransitioning> animationController(
        NavigationController &navigation,
        TransitionOperation operation,
        const std::shared_ptr<ViewController> &from,
        const std::shared_ptr<ViewController> &to
    ) {
        return nullptr;
    }

    virtual std::shared_ptr<InteractiveTransitioning> interactionController(
        NavigationController &navigation, const std::shared_ptr<AnimatedTransitioning> &animator
    ) {
        return nullptr;
    }

    virtual void willShow(
        NavigationController &navigation, const std::shared_ptr<ViewController> &controller, bool animated
    ) {}

    virtual void didShow(
        NavigationController &navigation, const std::shared_ptr<ViewController> &controller, bool animated
    ) {}
};

// Owns the navigation stack, navigation bar, content container and interaction driver.
class NavigationController : public ViewController {
    public:
    void setPreferredContentSize(ipr::Size size) override;

    ipr::Size preferredContentSize() const override;

    std::shared_ptr<NavigationBar> navigationBar();

    bool isNavigationBarHidden() const {
        return navigationBarHidden_;
    }

    void setNavigationBarHidden(bool hidden);

    std::shared_ptr<ScreenEdgePanGestureRecognizer> interactivePopGestureRecognizer();

    std::shared_ptr<PanGestureRecognizer> interactiveContentPopGestureRecognizer();

    void setDelegate(const std::shared_ptr<NavigationControllerDelegate> &delegate) {
        delegate_ = delegate;
    }

    const std::vector<std::shared_ptr<ViewController>> &viewControllers() const {
        return stack_;
    }

    std::shared_ptr<ViewController> topViewController() const;

    std::shared_ptr<ViewController> visibleViewController() const;

    std::shared_ptr<ViewController> childForHomeIndicatorAutoHidden() const override;

    void setViewControllers(
        std::vector<std::shared_ptr<ViewController>> controllers,
        bool animated = false,
        Completion completion = {}
    );

    void pushViewController(
        const std::shared_ptr<ViewController> &controller, bool animated = true, Completion completion = {}
    );

    std::shared_ptr<ViewController> popViewController(bool animated = true, Completion completion = {});

    std::vector<std::shared_ptr<ViewController>> popToViewController(
        const std::shared_ptr<ViewController> &controller, bool animated = true, Completion completion = {}
    );

    std::vector<std::shared_ptr<ViewController>>
    popToRootViewController(bool animated = true, Completion completion = {});

    protected:
    void viewDidLoad() override;

    void viewWillAppear(bool animated) override;

    void viewDidAppear(bool animated) override;

    void viewWillDisappear(bool animated) override;

    void viewDidDisappear(bool animated) override;

    std::shared_ptr<View> transitionContainerView() override;

    void viewWillLayoutSubviews() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    void viewControllerTransitionWillBegin(const TransitionContext &context) override;

    void viewControllerTransitionWillComplete(const TransitionContext &context, bool completed) override;

    std::vector<std::shared_ptr<ViewController>> childrenForAppearanceForwarding() const override;

    private:
    friend class NavigationInteractionController;
    friend class detail::navigationController::LargeTitleScrollObserver;

    // MARK: Large titles
    // The bar folds its large title row as the top controller's content scroll view scrolls up, as
    // _updateTopViewFramesToMatchScrollOffsetInViewController:contentScrollView:topLayoutType:.

    // Whether the controller shows a large title: the bar prefers them, the height is not compact,
    // and its item's display mode (Automatic follows the item below) allows one.
    bool showsLargeTitle(const std::shared_ptr<ViewController> &controller) const;

    void updateLargeTitle();

    // Tells the top controller's content scroll view where the bar covers its top edge.
    void updateTopEdgeBar();

    void largeTitleScrollViewDidScroll(ScrollView &scrollView);

    void largeTitleScrollViewWillEndDragging(ScrollView &scrollView, ipr::Point &target);

    // The ranges a release of the tracked scroll view may settle in beyond its content, so short content
    // can fold the large title and bring it back (the scroll observer's answers).
    EdgeInsets revealableContentPaddingForObservedScrollView(
        ScrollView &scrollView, bool includeContentWithCollapsedAffinity
    );

    EdgeInsets collapsableContentPaddingForObservedScrollView(ScrollView &scrollView);

    // Whether the top controller's content scroll view takes the bar into its content inset, so the bar
    // can snap and pad it (_insetsOfTopViewControllerScrollViewAutomaticallyAdjustedForLargeTitleView).
    bool
    insetsOfTopViewControllerScrollViewAutomaticallyAdjustedForLargeTitleView(ScrollView &scrollView) const;

    // The title a controller's large title shows: its item's, else its own.
    std::string largeTitleText(ViewController &controller) const;

    // Sets the large title row's height. When the row appears or folds away during an interactive
    // scroll, the titles animate; `speed` is how fast the content moves then, in points per second.
    // `velocity`: the observed scroll view's vertical velocity in points per second.
    void applyLargeTitleHeight(double height, double velocity = 0);

    void setLargeTitleInteractiveScroll(ScrollView &scrollView, bool interactive);

    // Sets the top item's scroll edge progress from its observed content scroll view
    // (_updateManualScrollEdgeAppearanceProgressForScrollView:navigationItem:).
    void updateManualScrollEdgeAppearanceProgress(ScrollView &scrollView, NavigationItem &item);

    // Makes the controller the one whose large title shows (null for none). The previous controller's
    // title stays in its content while a transition moves it away, as UIKit's snapshot of it does.
    void setLargeTitleController(const std::shared_ptr<ViewController> &controller);

    // The bar height the content scroll view's offset proposes
    // (_possibleTopViewsHeightBasedOnContentOffsetForScrollView).
    double possibleTopViewsHeightBasedOnContentOffsetForScrollView(const ScrollView &scrollView);

    // The bar height a push or a pop lays out for the incoming controller whose content scroll view is
    // `scrollView` (-[UINavigationController
    // _calculateTopViewFramesFromLayoutHeightsWithViewController:...]).
    double calculateTopViewFramesFromLayoutHeights(const ScrollView *scrollView);

    // Measures the large title row at rest again for the bar's traits and width.
    void reloadLargeTitleRestingHeight();

    std::shared_ptr<detail::navigationController::LargeTitleScrollObserver> largeTitleObserver_;
    std::shared_ptr<detail::navigationController::LargeTitleView> largeTitleView_;
    std::shared_ptr<detail::navigationController::LargeTitleView> outgoingLargeTitleView_;
    std::weak_ptr<ScrollView> largeTitleScrollView_;
    std::weak_ptr<ViewController> largeTitleController_;
    double largeTitleHeight_ = 0;
    // The controllers of the stack that have not shown a large title since the split view context last
    // changed (updateLargeTitle).
    std::vector<std::weak_ptr<ViewController>> largeTitleContextChangedControllers_;
    // The large title row's height at rest the bar lays its item out with (the item layout's cached
    // layout heights), and the bar width it was measured at.
    double largeTitleRestingHeight_ = 0;
    double largeTitleLayoutWidth_ = -1;
    bool updatingLargeTitle_ = false;
    bool largeTitleInteractive_ = false;
    // Set while the bar unfolds its large title during an interactive scroll.
    bool animatesTopEdgeBar_ = false;

    ipr::Rect frameForChild(const std::shared_ptr<ViewController> &controller);

    bool canBeginInteractivePop() const;
    void beginInteractivePop();

    void updateNavigationItems(bool transitioning);

    void changeStack(
        std::vector<std::shared_ptr<ViewController>> controllers,
        bool animated,
        TransitionOperation operation,
        Completion completion,
        bool loadsView = true
    );
    std::vector<std::shared_ptr<ViewController>> stack_;
    std::vector<std::shared_ptr<ViewController>> previousStack_;
    std::weak_ptr<NavigationControllerDelegate> delegate_;
    std::shared_ptr<NavigationBar> navigationBar_;
    std::shared_ptr<View> contentView_;
    std::shared_ptr<NavigationInteractionController> interaction_;
    std::shared_ptr<ViewController> appearanceTop_;
    bool navigationBarHidden_ = false;
    // The layout direction the transitions and pop gestures were last configured for.
    bool shouldReverseLayoutDirection_ = false;
    bool startingInteractivePop_ = false;
    bool changing_ = false;
};
} // namespace uiui
