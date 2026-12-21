//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/View/View.h"
#include "UiUi/Controllers/Transition/TransitionTypes.h"
#include <functional>

namespace uiui {
class NavigationItem;
class ScrollView;
class NavigationController;
class SplitViewController;
class TransitionContext;
class TransitionCoordinator;
class AnimatedTransitioning;
class InteractiveTransitioning;
class TransitioningDelegate;
class PresentationController;
class SheetPresentationController;
class TransitionView;
struct TransitionRequest;

class ViewController : public Responder {
    public:
    ~ViewController() override;

    std::shared_ptr<View> view();

    void setView(std::shared_ptr<View> view);

    const std::string &title() const {
        return title_;
    }

    void setTitle(std::string title);

    std::shared_ptr<NavigationItem> navigationItem();

    std::shared_ptr<NavigationController> navigationController() const;

    // The nearest split view controller among the controller's ancestors, as splitViewController.
    std::shared_ptr<SplitViewController> splitViewController() const;

    ScreenEdge edgesForExtendedLayout() const {
        return extendedEdges_;
    }

    void setEdgesForExtendedLayout(ScreenEdge edges);

    bool extendedLayoutIncludesOpaqueBars() const {
        return includesOpaqueBars_;
    }

    void setExtendedLayoutIncludesOpaqueBars(bool enabled);

    EdgeInsets additionalSafeAreaInsets() const {
        return additionalSafeAreaInsets_;
    }

    void setAdditionalSafeAreaInsets(EdgeInsets insets);

    virtual void viewSafeAreaInsetsDidChange();

    // The smallest margins of the root view, as systemMinimumLayoutMargins: none at the top and
    // bottom, and at the sides 16 points when the view is at most 402 points wide or has a safe area
    // on both sides, otherwise 20. A navigation controller's children use the navigation
    // controller's; a controller whose view is placed by hand has none.
    DirectionalEdgeInsets systemMinimumLayoutMargins() const;

    // Whether the root view's margins are at least the system minimum; true by default.
    bool viewRespectsSystemMinimumLayoutMargins() const {
        return respectsSystemMinimumLayoutMargins_;
    }

    void setViewRespectsSystemMinimumLayoutMargins(bool respects);

    // Called when the root view's layout margins change.
    virtual void viewLayoutMarginsDidChange();

    // The status bar style the controller wants while it decides it, as preferredStatusBarStyle.
    virtual StatusBarStyle preferredStatusBarStyle() const;

    // A child that decides the status bar style instead, as childViewControllerForStatusBarStyle.
    virtual std::shared_ptr<ViewController> childForStatusBarStyle() const;

    // Asks the host to read the status bar style again, as setNeedsStatusBarAppearanceUpdate.
    void setNeedsStatusBarAppearanceUpdate();

    virtual bool prefersHomeIndicatorAutoHidden() const;

    virtual std::shared_ptr<ViewController> childForHomeIndicatorAutoHidden() const;

    // Walks the child chain until a controller answers leaf ownership.
    std::shared_ptr<const ViewController> effectiveHomeIndicatorAutoHiddenViewController() const;

    // Notifies the hosting scene to re-evaluate prefersHomeIndicatorAutoHidden.
    void setNeedsUpdateOfHomeIndicatorAutoHidden();

    // The scroll view whose content the navigation bar tracks at an edge (top or bottom), as
    // contentScrollViewForEdge:. Null unless set with setContentScrollView; the navigation
    // controller then falls back to UIKit's heuristic: the view itself, or its first scroll view.
    std::shared_ptr<ScrollView> contentScrollView(ScreenEdge edge) const;

    // Sets the content scroll view for the top edge, the bottom edge, or both.
    void setContentScrollView(const std::shared_ptr<ScrollView> &scrollView, ScreenEdge edges);

    // The traits of the controller, as UIViewController.traitCollection: those its view inherits,
    // with the controller's overrides applied. Before the view loads, they come from the parent
    // or presenting controller.
    TraitCollection traitCollection() const;

    // Traits that replace the inherited ones for the controller, its view hierarchy and its
    // children, as UIViewController.traitOverrides. Unspecified traits are inherited.
    const TraitCollection &traitOverrides() const {
        return traitOverrides_;
    }

    void setTraitOverrides(TraitCollection overrides);

    UserInterfaceStyle overrideUserInterfaceStyle() const {
        return traitOverrides_.userInterfaceStyle;
    }

    void setOverrideUserInterfaceStyle(UserInterfaceStyle style);

    // Traits a container gives one of its children, as setOverrideTraitCollection:forChildViewController:.
    // They apply over the traits the child inherits and under the child's own overrides. `child` must be a
    // child of this controller; the overrides end when it leaves.
    void setOverrideTraitCollection(TraitCollection overrides, const std::shared_ptr<ViewController> &child);

    TraitCollection overrideTraitCollection(const std::shared_ptr<ViewController> &child) const;

    bool isViewLoaded() const {
        return bool(view_);
    }

    std::shared_ptr<Responder> nextResponder() const override;

    std::shared_ptr<Window> window() const override;

    using Completion = std::function<void(bool)>;

    std::shared_ptr<ViewController> parentViewController() const {
        return parent_.lock();
    }

    std::vector<std::shared_ptr<ViewController>> children() const {
        return children_;
    }

    void addChild(const std::shared_ptr<ViewController> &child);

    void removeFromParent();

    virtual void willMoveToParent(const std::shared_ptr<ViewController> &parent);

    virtual void didMoveToParent(const std::shared_ptr<ViewController> &parent);

    void beginAppearanceTransition(bool appearing, bool animated);

    void endAppearanceTransition();

    AppearanceState appearanceState() const {
        return appearance_;
    }

    bool isMovingToParent() const {
        return movingToParent_;
    }

    bool isMovingFromParent() const {
        return movingFromParent_;
    }

    bool isBeingPresented() const {
        return beingPresented_;
    }

    bool isBeingDismissed() const {
        return beingDismissed_;
    }

    bool isTransitioning() const;

    std::shared_ptr<ViewController> presentedViewController() const {
        return presented_;
    }

    std::shared_ptr<ViewController> presentingViewController() const {
        return presenting_.lock();
    }

    // The controller presenting this one, or the one a sheet style will present it with: UIKit makes it on
    // first access and keeps it until the presentation.
    std::shared_ptr<PresentationController> presentationController();

    // The sheet presentation controller when the resolved style is a page or form sheet, else null
    // (sheetPresentationController).
    std::shared_ptr<SheetPresentationController> sheetPresentationController();

    // preferredContentSize: the size a form sheet takes (zero for the default). A navigation controller adds
    // its bar.
    virtual ipr::Size preferredContentSize() const {
        return preferredContentSize_;
    }

    virtual void setPreferredContentSize(ipr::Size size);

    // isModalInPresentation: whether a drag or a tap outside may not dismiss it.
    bool isModalInPresentation() const {
        return modalInPresentation_;
    }

    void setModalInPresentation(bool modal) {
        modalInPresentation_ = modal;
    }

    std::shared_ptr<TransitionCoordinator> transitionCoordinator() const;

    // The resolved style: Automatic is FormSheet.
    PresentationStyle modalPresentationStyle() const {
        return style_ == PresentationStyle::Automatic ? PresentationStyle::FormSheet : style_;
    }

    void setModalPresentationStyle(PresentationStyle style);

    void setTransitioningDelegate(const std::shared_ptr<TransitioningDelegate> &delegate);

    std::shared_ptr<TransitioningDelegate> transitioningDelegate() const {
        return delegate_.lock();
    }

    void present(
        const std::shared_ptr<ViewController> &controller, bool animated = true, Completion completion = {}
    );

    void dismiss(bool animated = true, Completion completion = {});

    // Both controllers must already be children. The caller commits containment
    // changes in completion; the framework restores views on cancellation.
    void transition(
        const std::shared_ptr<ViewController> &from,
        const std::shared_ptr<ViewController> &to,
        bool animated = true,
        std::shared_ptr<AnimatedTransitioning> animator = {},
        std::shared_ptr<InteractiveTransitioning> interactor = {},
        Completion completion = {},
        TransitionOperation operation = TransitionOperation::Replace
    );

    protected:
    // The system minimum margins a child's root view takes: the container's own by default
    // (_setContentOverlayInsets:andLeftMargin:rightMargin: stores the container's margins for its children).
    virtual DirectionalEdgeInsets systemMinimumLayoutMarginsForChild(const ViewController &child) const;

    // The side margins for a root view `width` points wide, as
    // +_horizontalContentMarginForViewWidth:safeAreaInsets:traitCollection:: 16 points up to the 6.3-inch
    // iPhone's width or with a safe area on both sides, otherwise 20.
    static DirectionalEdgeInsets horizontalContentMarginForViewWidth(double width, EdgeInsets safeArea);

    virtual std::shared_ptr<View> transitionContainerView();

    virtual void viewControllerTransitionWillBegin(const TransitionContext &context);

    virtual void viewControllerTransitionWillComplete(const TransitionContext &context, bool completed);

    virtual void viewWillAppear(bool animated);

    virtual void viewIsAppearing(bool animated);

    virtual void viewDidAppear(bool animated);

    virtual void viewWillDisappear(bool animated);

    virtual void viewDidDisappear(bool animated);

    virtual void viewWillLayoutSubviews();

    virtual void viewDidLayoutSubviews();

    virtual std::vector<std::shared_ptr<ViewController>> childrenForAppearanceForwarding() const;

    virtual void loadView();

    virtual void viewDidLoad();

    // Called when the controller's trait collection changes, before its view's subtree receives
    // the change.
    virtual void traitCollectionDidChange(const TraitCollection &previous);

    private:
    friend class Window;
    friend class NavigationController;
    friend class SplitViewController;
    friend class View;

    void updateHierarchyAppearance(bool visible);

    // The root view reads its insets and margins again (a container changed what it gives the child).
    void setEnvironmentNeedsUpdate();

    // _contentOrObservableScrollViewForEdge: the explicit content scroll view, else the heuristic.
    std::shared_ptr<ScrollView> contentOrObservableScrollView(ScreenEdge edge) const;

    // As a navigation controller child, marks the content scroll views so an automatic adjustment
    // adds the top and bottom safe area even to content that does not scroll vertically
    // (_updateViewSafeAreaInsetsAndEagerlyUpdateContentScrollView:).
    void updateContentScrollViewsForNavigation(bool translucentBar);

    TraitCollection inheritedTraitCollection() const;

    void updateTraitCollection(const TraitCollection &traits);

    // A view that is no longer this controller's view, from setView or when the controller is destroyed,
    // stops reading its insets and margins. The caller updates its traits, which runs callbacks.
    static void detachView(View &view);

    // The insets a container's bars overlay on the view (_setContentOverlayInsets:); the view's
    // safe area replaces its inherited insets with them.
    void setContentOverlayInsets(EdgeInsets insets);

    void presentFrom(
        const std::shared_ptr<ViewController> &controller,
        bool animated,
        Completion completion,
        const std::shared_ptr<ViewController> &source
    );

    std::shared_ptr<TransitionContext> prepareTransition(
        const std::shared_ptr<ViewController> &from,
        const std::shared_ptr<ViewController> &to,
        const std::shared_ptr<TransitionView> &container,
        const std::shared_ptr<View> &fromView,
        const std::shared_ptr<View> &toView,
        bool animated,
        TransitionOperation operation,
        std::shared_ptr<AnimatedTransitioning> animator,
        std::shared_ptr<InteractiveTransitioning> interactor
    );

    void runTransition(
        const std::shared_ptr<TransitionContext> &context,
        bool fromAppearance,
        bool toAppearance,
        Completion hierarchyCompletion,
        Completion completion,
        std::function<void()> willBegin = {}
    );
    ScreenEdge extendedEdges_ = ScreenEdge::All;
    bool includesOpaqueBars_ = false;
    EdgeInsets additionalSafeAreaInsets_;
    EdgeInsets contentOverlayInsets_;
    bool usesContentOverlayInsets_ = false;
    std::string title_;
    TraitCollection traitOverrides_;
    // The overrides the parent gives this controller (setOverrideTraitCollection).
    TraitCollection parentTraitOverrides_;
    TraitCollection traitCollection_;
    std::shared_ptr<NavigationItem> navigationItem_;
    std::shared_ptr<View> view_;
    std::weak_ptr<ViewController> parent_;
    std::vector<std::shared_ptr<ViewController>> children_;
    std::vector<std::shared_ptr<ViewController>> appearanceChildren_;
    std::shared_ptr<ViewController> presented_;
    std::weak_ptr<ViewController> presenting_;
    std::weak_ptr<TransitioningDelegate> delegate_;
    std::shared_ptr<PresentationController> presentation_;
    std::shared_ptr<TransitionRequest> transitionRequest_;
    std::weak_ptr<TransitionCoordinator> coordinator_;
    AppearanceState appearance_ = AppearanceState::Disappeared;
    PresentationStyle style_ = PresentationStyle::Automatic;
    std::shared_ptr<PresentationController> temporaryPresentation_;
    ipr::Size preferredContentSize_;
    bool modalInPresentation_ = false;
    unsigned appearanceDepth_ = 0;
    uint64_t appearanceRevision_ = 0;
    bool appearanceAnimated_ = false;
    bool beingPresented_ = false;
    bool beingDismissed_ = false;
    bool changingContainment_ = false;
    bool movingToParent_ = false;
    bool movingFromParent_ = false;
    bool appearanceNotified_ = false;
    bool transitionBusy_ = false;
    std::weak_ptr<Window> rootWindow_;
    std::weak_ptr<ScrollView> topContentScrollView_;
    std::weak_ptr<ScrollView> bottomContentScrollView_;
    bool translucentNavigationBar_ = false;
    bool respectsSystemMinimumLayoutMargins_ = true;
};
} // namespace uiui
