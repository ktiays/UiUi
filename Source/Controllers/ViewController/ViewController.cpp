//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Controllers/ViewController.h"
#include "UiUi/Controllers/Presentation/SheetPresentationController.h"
#include "UiUi/Views/ScrollView/ScrollView.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include <cmath>
#include <stdexcept>
#include "UiUi/Views/NavigationItem/NavigationItem.h"
#include "UiUi/Controllers/NavigationController/NavigationController.h"
#include "UiUi/Controllers/SplitViewController/SplitViewController.h"
#include "Source/Controllers/Transition/Internal/TransitionRequest.h"
#include <algorithm>
#include "UiUi/Controllers/Transition/TransitionContext.h"
#include "UiUi/Controllers/Transition/TransitionCoordinator.h"
#include "UiUi/Controllers/Transition/TransitioningDelegate.h"
#include <unordered_set>

namespace uiui {
ViewController::~ViewController() {
    if (view_) {
        detachView(*view_);
        // traitCollectionDidChange may throw; the view's next layout visit runs it instead.
        view_->traitCollectionNeedsUpdate_ = true;
    }
}

void ViewController::detachView(View &view) {
    view.controller_.reset();
    view.observedMinimumMargins_.reset();
    view.setEnvironmentNeedsUpdate();
}

void ViewController::setEdgesForExtendedLayout(ScreenEdge edges) {
    extendedEdges_ = edges;
    if (auto parent = parent_.lock(); parent && parent->isViewLoaded()) {
        parent->view()->setNeedsLayout();
    }
}

void ViewController::setExtendedLayoutIncludesOpaqueBars(bool enabled) {
    includesOpaqueBars_ = enabled;
    if (auto parent = parent_.lock(); parent && parent->isViewLoaded()) {
        parent->view()->setNeedsLayout();
    }
}

void ViewController::setAdditionalSafeAreaInsets(EdgeInsets insets) {
    additionalSafeAreaInsets_ = insets;
    if (view_) {
        view_->setEnvironmentNeedsUpdate();
        view_->setNeedsLayout();
    }
}

void ViewController::setContentOverlayInsets(EdgeInsets insets) {
    if (usesContentOverlayInsets_ && insets == contentOverlayInsets_) {
        return;
    }
    usesContentOverlayInsets_ = true;
    contentOverlayInsets_ = insets;
    if (view_) {
        view_->setEnvironmentNeedsUpdate();
    }
}

void ViewController::viewSafeAreaInsetsDidChange() {}

StatusBarStyle ViewController::preferredStatusBarStyle() const {
    return StatusBarStyle::Default;
}

std::shared_ptr<ViewController> ViewController::childForStatusBarStyle() const {
    return nullptr;
}

void ViewController::setNeedsStatusBarAppearanceUpdate() {
    if (const auto window = this->window()) {
        if (const auto scene = window->windowScene()) {
            scene->setNeedsStatusBarAppearanceUpdate();
        }
    }
}

bool ViewController::prefersHomeIndicatorAutoHidden() const {
    return false;
}

std::shared_ptr<ViewController> ViewController::childForHomeIndicatorAutoHidden() const {
    return nullptr;
}

std::shared_ptr<const ViewController>
ViewController::effectiveHomeIndicatorAutoHiddenViewController() const {
    auto current = std::static_pointer_cast<const ViewController>(shared_from_this());
    std::unordered_set<const ViewController *> visited;
    while (current && visited.insert(current.get()).second) {
        const auto child = current->childForHomeIndicatorAutoHidden();
        if (!child) {
            break;
        }
        current = child;
    }
    return current;
}

void ViewController::setNeedsUpdateOfHomeIndicatorAutoHidden() {
    if (const auto window = this->window()) {
        if (const auto scene = window->windowScene()) {
            scene->setNeedsUpdateOfHomeIndicatorAutoHidden();
        }
    }
}

DirectionalEdgeInsets ViewController::systemMinimumLayoutMargins() const {
    // Child controllers inherit their parent's minimum margins; a window's root or a presented
    // controller computes horizontal content margins from view width and safe area insets.
    if (const auto parent = parentViewController()) {
        return parent->systemMinimumLayoutMarginsForChild(*this);
    }
    const auto window = this->window();
    if (!view_ || !window) {
        return {};
    }
    const bool placedByWindow = rootWindow_.lock() == window || presentingViewController();
    if (!placedByWindow) {
        return {};
    }
    return horizontalContentMarginForViewWidth(view_->bounds().size.width, window->safeAreaInsets());
}

DirectionalEdgeInsets ViewController::systemMinimumLayoutMarginsForChild(const ViewController &) const {
    return systemMinimumLayoutMargins();
}

DirectionalEdgeInsets ViewController::horizontalContentMarginForViewWidth(double width, EdgeInsets safeArea) {
    // Compact width threshold separating 16 pt and 20 pt horizontal content margins.
    constexpr double referenceWidth = 402;
    const bool slim = width <= referenceWidth || (safeArea.left > 0 && safeArea.right > 0);
    const double margin = slim ? 16 : 20;
    return {0, margin, 0, margin};
}

void ViewController::setEnvironmentNeedsUpdate() {
    if (view_) {
        view_->setEnvironmentNeedsUpdate();
    }
}

void ViewController::setViewRespectsSystemMinimumLayoutMargins(bool respects) {
    if (respects == respectsSystemMinimumLayoutMargins_) {
        return;
    }
    respectsSystemMinimumLayoutMargins_ = respects;
    if (view_) {
        view_->setEnvironmentNeedsUpdate();
        view_->setNeedsLayout();
    }
}

void ViewController::viewLayoutMarginsDidChange() {}

std::shared_ptr<ScrollView> ViewController::contentScrollView(ScreenEdge edge) const {
    switch (edge) {
        case ScreenEdge::Top:
            return topContentScrollView_.lock();
        case ScreenEdge::Bottom:
            return bottomContentScrollView_.lock();
        default:
            throw std::invalid_argument("A content scroll view belongs to the top or the bottom edge");
    }
}

void ViewController::setContentScrollView(const std::shared_ptr<ScrollView> &scrollView, ScreenEdge edges) {
    const auto mask = static_cast<unsigned>(edges);
    if (mask & static_cast<unsigned>(ScreenEdge::Top)) {
        topContentScrollView_ = scrollView;
    }
    if (mask & static_cast<unsigned>(ScreenEdge::Bottom)) {
        bottomContentScrollView_ = scrollView;
    }
}

std::shared_ptr<ScrollView> ViewController::contentOrObservableScrollView(ScreenEdge edge) const {
    if (auto explicitView = contentScrollView(edge)) {
        return explicitView;
    }
    if (!view_) {
        return nullptr;
    }
    if (auto scrollView = std::dynamic_pointer_cast<ScrollView>(view_)) {
        return scrollView;
    }
    if (translucentNavigationBar_) {
        auto current = view_;
        while (current && !std::dynamic_pointer_cast<ScrollView>(current)) {
            const auto children = current->subviews();
            current = children.empty() ? nullptr : children.front();
        }
        return std::dynamic_pointer_cast<ScrollView>(current);
    }
    const auto children = view_->subviews();
    if (children.size() == 1) {
        if (auto scrollView = std::dynamic_pointer_cast<ScrollView>(children.front())) {
            const auto bounds = view_->bounds();
            const auto size = scrollView->bounds().size;
            const auto center = scrollView->center();
            if (size == bounds.size && center.x == bounds.size.width / 2 &&
                center.y == bounds.size.height / 2) {
                return scrollView;
            }
        }
    }
    return nullptr;
}

void ViewController::updateContentScrollViewsForNavigation(bool translucentBar) {
    translucentNavigationBar_ = translucentBar;
    for (const auto edge : {ScreenEdge::Top, ScreenEdge::Bottom}) {
        if (auto scrollView = contentOrObservableScrollView(edge)) {
            scrollView->setAppliesVerticalSafeAreaToNonscrollingContent(true);
        }
    }
}

void ViewController::setTitle(std::string title) {
    title_ = std::move(title);

    if (navigationItem_) {
        navigationItem_->setTitle(title_);
    }
}

std::shared_ptr<NavigationItem> ViewController::navigationItem() {
    if (!navigationItem_) {
        navigationItem_ = std::make_shared<NavigationItem>(title_);
    }
    return navigationItem_;
}

std::shared_ptr<NavigationController> ViewController::navigationController() const {
    for (auto parent = parentViewController(); parent; parent = parent->parentViewController()) {
        if (auto navigation = std::dynamic_pointer_cast<NavigationController>(parent)) {
            return navigation;
        }
    }
    return nullptr;
}

std::shared_ptr<SplitViewController> ViewController::splitViewController() const {
    for (auto parent = parentViewController(); parent; parent = parent->parentViewController()) {
        if (auto split = std::dynamic_pointer_cast<SplitViewController>(parent)) {
            return split;
        }
    }
    return nullptr;
}

std::shared_ptr<View> ViewController::transitionContainerView() {
    return view();
}

std::shared_ptr<View> ViewController::view() {
    if (!view_) {
        loadView();
        if (!view_) {
            throw std::logic_error("loadView must install a view");
        }
        viewDidLoad();
    }
    return view_;
}

void ViewController::setView(std::shared_ptr<View> view) {
    if (view_ && isTransitioning()) {
        throw std::logic_error("Cannot replace a view during a transition");
    }
    if (view == view_) {
        return;
    }
    if (view_ && view_->superview()) {
        throw std::logic_error("Detach the controller view before replacing it");
    }
    if (view &&
        (view->superview() || !view->controller_.expired() || std::dynamic_pointer_cast<Window>(view))) {
        throw std::invalid_argument("A controller requires an unowned detached view");
    }
    const auto self = std::static_pointer_cast<ViewController>(shared_from_this());

    if (!view_) {
        traitCollection_ = traitCollection();
    }
    const auto previous = std::exchange(view_, std::move(view));
    if (previous) {
        detachView(*previous);
        previous->updateTraitCollection();
    }
    if (view_) {
        view_->controller_ = self;
        view_->setEnvironmentNeedsUpdate();
        view_->updateTraitCollection();
    }
}

void ViewController::loadView() {
    setView(std::make_shared<View>());
}

void ViewController::viewDidLoad() {}

TraitCollection ViewController::traitCollection() const {
    return view_ ? traitCollection_
                 : inheritedTraitCollection().applying(parentTraitOverrides_).applying(traitOverrides_);
}

void ViewController::setTraitOverrides(TraitCollection overrides) {
    if (!std::isfinite(overrides.displayScale) || overrides.displayScale < 0) {
        throw std::invalid_argument("A display scale must be finite and nonnegative");
    }
    if (overrides.glassTintAmount && !(*overrides.glassTintAmount >= 0 && *overrides.glassTintAmount <= 1)) {
        throw std::invalid_argument("A glass tint amount must be between 0 and 1");
    }
    if (overrides == traitOverrides_) {
        return;
    }
    traitOverrides_ = overrides;
    if (view_) {
        view_->updateTraitCollection();
    }
}

void ViewController::setOverrideTraitCollection(
    TraitCollection overrides, const std::shared_ptr<ViewController> &child
) {
    if (!child || child->parent_.lock().get() != this) {
        throw std::invalid_argument("Trait overrides apply only to a child controller");
    }
    if (!std::isfinite(overrides.displayScale) || overrides.displayScale < 0) {
        throw std::invalid_argument("A display scale must be finite and nonnegative");
    }
    if (overrides.glassTintAmount && !(*overrides.glassTintAmount >= 0 && *overrides.glassTintAmount <= 1)) {
        throw std::invalid_argument("A glass tint amount must be between 0 and 1");
    }
    if (overrides == child->parentTraitOverrides_) {
        return;
    }
    child->parentTraitOverrides_ = overrides;
    if (child->view_) {
        child->view_->updateTraitCollection();
    }
}

TraitCollection ViewController::overrideTraitCollection(const std::shared_ptr<ViewController> &child) const {
    return child && child->parent_.lock().get() == this ? child->parentTraitOverrides_ : TraitCollection{};
}

void ViewController::setOverrideUserInterfaceStyle(UserInterfaceStyle style) {
    auto overrides = traitOverrides_;
    overrides.userInterfaceStyle = style;
    setTraitOverrides(overrides);
}

void ViewController::traitCollectionDidChange(const TraitCollection &) {}

TraitCollection ViewController::inheritedTraitCollection() const {
    if (view_ && view_->superview()) {
        return view_->inheritedTraitCollection_;
    }
    if (const auto parent = parent_.lock()) {
        return parent->traitCollection();
    }
    if (const auto presenter = presenting_.lock()) {
        return presenter->traitCollection();
    }
    return view_ ? view_->inheritedTraitCollection_ : TraitCollection{};
}

void ViewController::updateTraitCollection(const TraitCollection &traits) {
    if (traits == traitCollection_) {
        return;
    }
    const auto lifetime = shared_from_this();
    const auto previous = std::exchange(traitCollection_, traits);
    traitCollectionDidChange(previous);
}

std::shared_ptr<Responder> ViewController::nextResponder() const {
    if (auto parent = parent_.lock()) {
        return parent;
    }
    return view_ ? view_->superview() : nullptr;
}

std::shared_ptr<Window> ViewController::window() const {
    if (auto owner = rootWindow_.lock()) {
        return owner;
    }
    if (view_) {
        if (auto owner = view_->window()) {
            return owner;
        }
    }
    if (auto parent = parent_.lock()) {
        return parent->window();
    }
    if (auto presenter = presenting_.lock()) {
        return presenter->window();
    }
    return nullptr;
}

void ViewController::addChild(const std::shared_ptr<ViewController> &child) {
    const auto self = std::static_pointer_cast<ViewController>(shared_from_this());

    if (!child || child.get() == this || child->parentViewController() || child->presentingViewController() ||
        child->window() || child->isTransitioning() || isTransitioning() || changingContainment_) {
        throw std::invalid_argument("Child controller is already owned or transitioning");
    }
    for (auto ancestor = self; ancestor; ancestor = ancestor->parentViewController()) {
        if (ancestor == child) {
            throw std::invalid_argument("Controller containment cannot form a cycle");
        }
    }
    changingContainment_ = true;
    try {
        child->willMoveToParent(self);
    } catch (...) {
        changingContainment_ = false;
        throw;
    }
    children_.push_back(child);

    child->parent_ = self;
    changingContainment_ = false;
    // A child's system minimum margins are its parent's.
    if (child->view_) {
        child->view_->setEnvironmentNeedsUpdate();
    }
}

void ViewController::removeFromParent() {
    auto parent = parent_.lock();

    if (!parent) {
        return;
    }
    if (parent->changingContainment_ || isTransitioning() || parent->isTransitioning() || presented_) {
        throw std::logic_error(
            "Cannot remove a controller while its hierarchy is transitioning or presenting"
        );
    }
    const auto self = std::static_pointer_cast<ViewController>(shared_from_this());

    parent_.reset();

    contentOverlayInsets_ = {};
    usesContentOverlayInsets_ = false;
    parentTraitOverrides_ = {};
    if (view_) {
        view_->setEnvironmentNeedsUpdate();
    }
    std::erase(parent->children_, self);

    didMoveToParent(nullptr);
}

void ViewController::willMoveToParent(const std::shared_ptr<ViewController> &parent) {
    movingToParent_ = bool(parent);

    movingFromParent_ = !parent;
}

void ViewController::didMoveToParent(const std::shared_ptr<ViewController> &) {
    movingToParent_ = false;
    movingFromParent_ = false;
}

void ViewController::viewControllerTransitionWillBegin(const TransitionContext &) {}

void ViewController::viewControllerTransitionWillComplete(const TransitionContext &, bool) {}

void ViewController::viewWillAppear(bool) {}

void ViewController::viewIsAppearing(bool) {}

void ViewController::viewDidAppear(bool) {}

void ViewController::viewWillDisappear(bool) {}

void ViewController::viewDidDisappear(bool) {}

void ViewController::viewWillLayoutSubviews() {}

void ViewController::viewDidLayoutSubviews() {}

std::vector<std::shared_ptr<ViewController>> ViewController::childrenForAppearanceForwarding() const {
    std::vector<std::shared_ptr<ViewController>> result;
    for (const auto &child : children_) {
        if (child->view_ && view_ && child->view_->isDescendantOfView(view_)) {
            result.push_back(child);
        }
    }
    return result;
}

void ViewController::beginAppearanceTransition(bool appearing, bool animated) {
    const auto target = appearing ? AppearanceState::Appearing : AppearanceState::Disappearing;
    if (appearanceDepth_ && appearance_ == target) {
        ++appearanceDepth_;
        return;
    }
    const auto revision = ++appearanceRevision_;
    appearanceDepth_ = 1;
    appearanceAnimated_ = animated;
    appearanceNotified_ = false;
    appearance_ = target;
    if (appearing) {
        view()->setNeedsLayout();
    }
    appearanceChildren_ = childrenForAppearanceForwarding();

    if (appearing) {
        viewWillAppear(animated);
    } else {
        viewWillDisappear(animated);
    }
    if (revision != appearanceRevision_ || !appearanceDepth_) {
        return;
    }
    const auto children = appearanceChildren_;
    for (const auto &child : children) {
        child->beginAppearanceTransition(appearing, animated);
    }
}

void ViewController::endAppearanceTransition() {
    if (!appearanceDepth_) {
        throw std::logic_error("Unbalanced appearance transition");
    }
    if (appearanceDepth_ == 1 && appearance_ == AppearanceState::Appearing && !appearanceNotified_) {
        view()->layoutIfNeeded();
    }
    if (--appearanceDepth_) {
        return;
    }
    const bool appearing = appearance_ == AppearanceState::Appearing;
    appearance_ = appearing ? AppearanceState::Appeared : AppearanceState::Disappeared;
    auto children = std::move(appearanceChildren_);

    for (const auto &child : children) {
        child->endAppearanceTransition();
    }
    if (appearing) {
        viewDidAppear(appearanceAnimated_);
    } else {
        viewDidDisappear(appearanceAnimated_);
    }
}

bool ViewController::isTransitioning() const {
    if (transitionBusy_ || transitionRequest_) {
        return true;
    }
    if (presented_ && presented_->isTransitioning()) {
        return true;
    }
    for (const auto &child : children_) {
        if (child->isTransitioning()) {
            return true;
        }
    }
    auto coordinator = coordinator_.lock();

    auto context = coordinator ? coordinator->context() : nullptr;
    return context && !context->isCompleted();
}

std::shared_ptr<TransitionCoordinator> ViewController::transitionCoordinator() const {
    if (auto coordinator = coordinator_.lock()) {
        return coordinator;
    }
    if (auto parent = parent_.lock()) {
        return parent->transitionCoordinator();
    }
    return nullptr;
}

void ViewController::setModalPresentationStyle(PresentationStyle style) {
    if (presentation_ || isTransitioning()) {
        throw std::logic_error("Presentation style is fixed while presented");
    }
    if (style != style_) {
        temporaryPresentation_.reset();
    }
    style_ = style;
}

std::shared_ptr<PresentationController> ViewController::presentationController() {
    if (presentation_) {
        return presentation_;
    }
    if (const auto style = modalPresentationStyle();
        !temporaryPresentation_ &&
        (style == PresentationStyle::PageSheet || style == PresentationStyle::FormSheet)) {
        // The provider's class for the style, made with no presenting controller until the presentation.
        temporaryPresentation_ = std::make_shared<SheetPresentationController>(
            std::static_pointer_cast<ViewController>(shared_from_this()), nullptr, style
        );
    }
    return temporaryPresentation_;
}

std::shared_ptr<SheetPresentationController> ViewController::sheetPresentationController() {
    return std::dynamic_pointer_cast<SheetPresentationController>(presentationController());
}

void ViewController::setPreferredContentSize(ipr::Size size) {
    preferredContentSize_ = size;
}

void ViewController::setTransitioningDelegate(const std::shared_ptr<TransitioningDelegate> &delegate) {
    delegate_ = delegate;
}

void ViewController::updateHierarchyAppearance(bool visible) {
    if (presented_ && presented_->presentation_ && presented_->presentation_->shouldRemovePresentersView()) {
        presented_->updateHierarchyAppearance(visible);
        return;
    }
    const bool appeared = appearance_ == AppearanceState::Appeared;
    if (appeared != visible) {
        beginAppearanceTransition(visible, false);
        if (visible) {
            view()->layoutIfNeeded();
        }
        endAppearanceTransition();
    }
    if (presented_) {
        presented_->updateHierarchyAppearance(visible);
    }
}
} // namespace uiui
