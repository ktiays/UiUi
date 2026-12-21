//
//  Created by ktiays on 2026/11/12.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Controllers/NavigationController/NavigationController.h"

namespace uiui {
// A two-column split view controller, as UISplitViewController with the double-column style under iOS 26's
// adaptive implementation. In a horizontally regular environment the primary column (a sidebar) sits
// beside the secondary column; in a compact one the split view collapses into the primary column's
// navigation controller, so the secondary column's controllers are pushed on top of the primary ones, and
// it expands again when the width becomes regular.  Each column is a navigation controller: a controller
// that is not one is wrapped in one the split view creates. The supplementary, compact and inspector
// columns, the overlay and displace display modes, the sidebar toggle button, column resizing, the sidebar
// glass and animated collapse and expansion are not provided.
class SplitViewController : public ViewController {
    public:
    // UISplitViewControllerColumn: primary 0, secondary 2.
    enum class Column { Primary, Secondary };

    class Delegate {
        public:
        virtual ~Delegate() = default;

        // splitViewController:topColumnForCollapsingToProposedTopColumn:: the column shown on top after a
        // collapse. UIKit proposes the secondary. When the answer is the primary, the secondary column's
        // controllers stay out of the primary navigation controller and return when the split view expands.
        virtual Column
        topColumnForCollapsingToProposedTopColumn(SplitViewController &split, Column proposed) {
            return proposed;
        }
    };

    // Sets the controller of a column, as setViewController:forColumn:. The columns are set before the
    // split view's view loads.
    void setViewController(const std::shared_ptr<ViewController> &controller, Column column);

    // The controller set for the column, not the navigation controller that wraps it, as
    // viewControllerForColumn:.
    std::shared_ptr<ViewController> viewController(Column column) const;

    // The navigation controller that shows the column: the controller set for it, or the one wrapping it.
    std::shared_ptr<NavigationController> navigationController(Column column) const;

    using ViewController::navigationController;

    void setDelegate(const std::shared_ptr<Delegate> &delegate) {
        delegate_ = delegate;
    }

    // Whether the split view shows only the primary column's navigation controller, as isCollapsed.
    bool isCollapsed() const {
        return collapsed_;
    }

    // The primary column's width while expanded, as primaryColumnWidth.
    double primaryColumnWidth() const;

    // Shows `controller` as the secondary column's content, as showDetailViewController:sender:. Expanded,
    // it replaces the secondary navigation controller's stack without animation; collapsed, it is pushed
    // on the primary navigation controller in place of the secondary controllers shown there. `controller`
    // must not be a navigation controller.
    void showDetailViewController(const std::shared_ptr<ViewController> &controller);

    std::shared_ptr<ViewController> childForHomeIndicatorAutoHidden() const override;

    protected:
    void loadView() override;

    void viewDidLoad() override;

    void viewWillLayoutSubviews() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    // Expanded, the sidebar's controllers take the margins of a root view as wide as the column (16 points
    // at 320 points wide); the secondary keeps the split view's margins.
    DirectionalEdgeInsets systemMinimumLayoutMarginsForChild(const ViewController &child) const override;

    private:
    // Collapses or expands the split view to match the horizontal size class. Waits while a column's
    // navigation controller is changing its stack; the next layout tries again.
    void updateLayoutEnvironment();

    void collapseColumns();

    void expandColumns();

    // The traits each column receives.
    void updateColumnTraits();

    // Adds the secondary column's view below the primary column's, or removes it, telling its controller
    // it appears or disappears while the split view is on screen.
    void setSecondaryColumnVisible(bool visible);

    std::shared_ptr<ViewController> primary_;
    std::shared_ptr<ViewController> secondary_;
    std::shared_ptr<NavigationController> primaryNavigation_;
    std::shared_ptr<NavigationController> secondaryNavigation_;
    std::weak_ptr<Delegate> delegate_;
    bool collapsed_ = false;
    // While collapsed, the secondary column's controllers pushed on the primary navigation controller; the
    // first of them in its stack marks where the secondary column begins. Empty when the delegate kept the
    // primary on top, which leaves the secondary controllers in their own navigation controller.
    std::vector<std::shared_ptr<ViewController>> collapsedSecondaryControllers_;
};
} // namespace uiui
