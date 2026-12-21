//
//  Created by ktiays on 2026/11/12.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Controllers/SplitViewController/SplitViewController.h"
#include <algorithm>
#include <stdexcept>


namespace uiui {
namespace {
constexpr double primaryMinimumWidth = 280;
constexpr double primaryPreferredWidth = 320;
constexpr double primaryMaximumWidth = 400;
constexpr double secondaryMinimumWidth = 448;
} // namespace

void SplitViewController::setViewController(
    const std::shared_ptr<ViewController> &controller, Column column
) {
    if (isViewLoaded()) {
        throw std::logic_error("A split view controller's columns are set before its view loads");
    }
    if (!controller) {
        throw std::invalid_argument("A split view column needs a controller");
    }
    auto &stored = column == Column::Primary ? primary_ : secondary_;
    auto &navigation = column == Column::Primary ? primaryNavigation_ : secondaryNavigation_;
    if (stored == controller) {
        return;
    }
    if (navigation) {
        navigation->willMoveToParent(nullptr);
        navigation->removeFromParent();
    }
    auto wrapped = std::dynamic_pointer_cast<NavigationController>(controller);
    if (!wrapped) {
        wrapped = std::make_shared<NavigationController>();
        wrapped->setViewControllers({controller});
    }
    addChild(wrapped);
    wrapped->didMoveToParent(std::static_pointer_cast<ViewController>(shared_from_this()));
    stored = controller;
    navigation = wrapped;
}

std::shared_ptr<ViewController> SplitViewController::viewController(Column column) const {
    return column == Column::Primary ? primary_ : secondary_;
}

std::shared_ptr<NavigationController> SplitViewController::navigationController(Column column) const {
    return column == Column::Primary ? primaryNavigation_ : secondaryNavigation_;
}

// The primary column takes its preferred width and shrinks toward its minimum only when the secondary
// column would be narrower than its minimum. The separator is 0 points wide.
double SplitViewController::primaryColumnWidth() const {
    const double width = isViewLoaded() ? view_->bounds().size.width : 0;
    const double preferred = std::clamp(primaryPreferredWidth, primaryMinimumWidth, primaryMaximumWidth);
    return std::clamp(width - secondaryMinimumWidth, primaryMinimumWidth, preferred);
}

void SplitViewController::showDetailViewController(const std::shared_ptr<ViewController> &controller) {
    if (!controller || std::dynamic_pointer_cast<NavigationController>(controller)) {
        throw std::invalid_argument(
            "A split view's detail is a controller that is not a navigation controller"
        );
    }
    if (!secondaryNavigation_) {
        setViewController(controller, Column::Secondary);
        return;
    }
    if (!collapsed_) {
        secondaryNavigation_->setViewControllers({controller}, false);
        return;
    }
    auto stack = primaryNavigation_->viewControllers();
    if (!collapsedSecondaryControllers_.empty()) {
        const auto first = std::find(stack.begin(), stack.end(), collapsedSecondaryControllers_.front());
        stack.erase(first, stack.end());
    }
    stack.push_back(controller);
    collapsedSecondaryControllers_ = {controller};
    primaryNavigation_->setViewControllers(stack, true);
}

std::shared_ptr<ViewController> SplitViewController::childForHomeIndicatorAutoHidden() const {
    if (collapsed_) {
        return primaryNavigation_;
    }
    return secondaryNavigation_ ? secondaryNavigation_ : primaryNavigation_;
}

void SplitViewController::loadView() {
    auto view = std::make_shared<View>();
    view->setBackgroundColor(Color::systemBackground());
    setView(view);
}

void SplitViewController::viewDidLoad() {
    ViewController::viewDidLoad();
    if (!primaryNavigation_) {
        throw std::logic_error("A split view controller needs a primary column");
    }
    // A secondary column without a controller is an empty navigation controller.
    if (!secondaryNavigation_) {
        secondaryNavigation_ = std::make_shared<NavigationController>();
        addChild(secondaryNavigation_);
        secondaryNavigation_->didMoveToParent(std::static_pointer_cast<ViewController>(shared_from_this()));
    }
    view_->addSubview(secondaryNavigation_->view());
    view_->addSubview(primaryNavigation_->view());
    updateColumnTraits();
    updateLayoutEnvironment();
}

void SplitViewController::traitCollectionDidChange(const TraitCollection &previous) {
    ViewController::traitCollectionDidChange(previous);
    // The split view collapses or expands as its size class changes, before its subtree receives the new
    // traits and before it appears in a window that gives it them; while a column's navigation controller
    // is changing its stack, the next layout does.
    if (isViewLoaded() && previous.horizontalSizeClass != traitCollection().horizontalSizeClass) {
        updateLayoutEnvironment();
        view_->setNeedsLayout();
    }
}

void SplitViewController::viewWillLayoutSubviews() {
    ViewController::viewWillLayoutSubviews();
    updateLayoutEnvironment();
    const auto bounds = view_->bounds();
    if (collapsed_) {
        primaryNavigation_->view()->setFrame(bounds);
        return;
    }
    // The sidebar is the primary navigation controller's view at the leading edge, spanning the full
    // height of the window with no inset or corner radius. The secondary navigation controller's view
    // spans the window beneath it, with its safe area starting at the sidebar's edge.
    const double width = primaryColumnWidth();
    const bool reverse =
        view_->effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
    primaryNavigation_->view()->setFrame(
        {reverse ? bounds.origin.x + bounds.size.width - width : bounds.origin.x,
         bounds.origin.y,
         width,
         bounds.size.height}
    );
    secondaryNavigation_->view()->setFrame(bounds);
    const auto safe = view_->safeAreaInsets();
    secondaryNavigation_->setContentOverlayInsets(
        {safe.top,
         reverse ? safe.left : std::max(safe.left, width),
         safe.bottom,
         reverse ? std::max(safe.right, width) : safe.right}
    );
}

DirectionalEdgeInsets
SplitViewController::systemMinimumLayoutMarginsForChild(const ViewController &child) const {
    if (!collapsed_ && &child == primaryNavigation_.get() && isViewLoaded()) {
        const auto safe = view_->safeAreaInsets();
        return horizontalContentMarginForViewWidth(primaryColumnWidth(), {0, safe.left, 0, 0});
    }
    return ViewController::systemMinimumLayoutMarginsForChild(child);
}

// Expanded, the primary column is horizontally compact with the split view context 1 and the secondary
// keeps the inherited size class with context 4; collapsed, both have context 0 and no size class
// override.
void SplitViewController::updateColumnTraits() {
    TraitCollection primary;
    TraitCollection secondary;
    if (collapsed_) {
        primary.splitViewControllerContext = SplitViewControllerContext::None;
        secondary.splitViewControllerContext = SplitViewControllerContext::None;
    } else {
        primary.horizontalSizeClass = UserInterfaceSizeClass::Compact;
        primary.splitViewControllerContext = SplitViewControllerContext::Primary;
        secondary.splitViewControllerContext = SplitViewControllerContext::Secondary;
    }
    setOverrideTraitCollection(primary, primaryNavigation_);
    setOverrideTraitCollection(secondary, secondaryNavigation_);
    // The sidebar's margins follow the column (systemMinimumLayoutMarginsForChild); its controllers' root
    // views take them through their parents.
    const auto invalidate = [](const auto &self, ViewController &controller) -> void {
        controller.setEnvironmentNeedsUpdate();
        for (const auto &child : controller.children()) {
            self(self, *child);
        }
    };
    invalidate(invalidate, *primaryNavigation_);
}

void SplitViewController::updateLayoutEnvironment() {
    const bool compact = traitCollection().horizontalSizeClass == UserInterfaceSizeClass::Compact;
    if (compact == collapsed_ || primaryNavigation_->isTransitioning() ||
        secondaryNavigation_->isTransitioning()) {
        return;
    }
    if (compact) {
        collapseColumns();
    } else {
        expandColumns();
    }
    setNeedsUpdateOfHomeIndicatorAutoHidden();
}

// On collapse, the secondary navigation controller's view controllers are moved onto the primary stack
// instead of nesting navigation controllers, showing the same controllers without animation.
void SplitViewController::collapseColumns() {
    auto top = Column::Secondary;
    if (const auto delegate = delegate_.lock()) {
        top = delegate->topColumnForCollapsingToProposedTopColumn(*this, top);
    }
    setSecondaryColumnVisible(false);
    // The columns take their collapsed traits and margins before the stacks change, which lays them out.
    collapsed_ = true;
    updateColumnTraits();
    const auto secondary = secondaryNavigation_->viewControllers();
    // Skip collapsing when the secondary navigation controller has no root controller.
    if (top != Column::Secondary || secondary.empty()) {
        return;
    }
    secondaryNavigation_->setViewControllers({}, false);
    auto stack = primaryNavigation_->viewControllers();
    stack.insert(stack.end(), secondary.begin(), secondary.end());
    primaryNavigation_->setViewControllers(stack, false);
    collapsedSecondaryControllers_ = secondary;
}

// On expand, each column shows its own navigation controller again, returning the secondary controllers
// still on the primary stack along with any controllers pushed above them (or restoring the saved stack
// if they were popped).
void SplitViewController::expandColumns() {
    collapsed_ = false;
    updateColumnTraits();
    if (!collapsedSecondaryControllers_.empty()) {
        auto stack = primaryNavigation_->viewControllers();
        const auto first = std::find(stack.begin(), stack.end(), collapsedSecondaryControllers_.front());
        std::vector<std::shared_ptr<ViewController>> secondary(first, stack.end());
        if (secondary.empty()) {
            secondary = collapsedSecondaryControllers_;
        } else {
            stack.erase(first, stack.end());
            primaryNavigation_->setViewControllers(stack, false);
        }
        collapsedSecondaryControllers_.clear();
        secondaryNavigation_->setViewControllers(secondary, false);
    }
    setSecondaryColumnVisible(true);
}

void SplitViewController::setSecondaryColumnVisible(bool visible) {
    const auto column = secondaryNavigation_->view();
    if ((column->superview() == view_) == visible) {
        return;
    }
    const bool appeared = appearanceState() == AppearanceState::Appeared;
    if (appeared) {
        secondaryNavigation_->beginAppearanceTransition(visible, false);
    }
    if (visible) {
        view_->insertSubview(column, 0);
    } else {
        column->removeFromSuperview();
    }
    if (appeared) {
        secondaryNavigation_->endAppearanceTransition();
    }
}
} // namespace uiui
