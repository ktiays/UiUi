//
//  Created by ktiays on 2026/9/23.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Animation/Spring.h"
#include "UiUi/Views/NavigationItem/NavigationItem.h"
#include "UiUi/Controllers/Transition/TransitionTypes.h"
#include <map>
#include <optional>

namespace uiui::detail::navigationBar {
class PlatterContainerView;
class PlatformGlassInteractionView;
} // namespace uiui::detail::navigationBar

namespace uiui::detail::contextMenu {
class ContextMenuView;
}

namespace uiui {
class NavigationController;
class NavigationBarContentView;

class NavigationBar : public View {
    public:
    NavigationBar();

    ~NavigationBar() override;

    const std::vector<std::shared_ptr<NavigationItem>> &items() const {
        return items_;
    }

    std::shared_ptr<NavigationItem> topItem() const;
    std::shared_ptr<NavigationItem> backItem() const;
    void setItems(std::vector<std::shared_ptr<NavigationItem>> items);

    void pushNavigationItem(const std::shared_ptr<NavigationItem> &item);

    std::shared_ptr<NavigationItem> popNavigationItem();

    // The bar buttons' tint: the bar's own tint (View::setTintColor), else label.
    Color barButtonTintColor() const {
        return definesTintColor() ? tintColor() : Color::label();
    }

    // Whether the bar lays out right to left: its effective layout direction.
    bool isRightToLeft() const {
        return effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
    }

    void setTranslucent(bool translucent);

    bool isTranslucent() const {
        return translucent_;
    }

    void setCompact(bool compact);

    bool isCompact() const {
        return compact_;
    }

    // Whether items show large titles below the bar's row, as prefersLargeTitles. The navigation
    // controller places the large title in its top controller's content scroll view and folds the
    // bar to its row as the content scrolls up.
    bool prefersLargeTitles() const {
        return prefersLargeTitles_;
    }

    void setPrefersLargeTitles(bool prefers);

    ipr::Size sizeThatFits(ipr::Size availableSize) const override;

    bool isTransitioning() const {
        return bool(outgoingContent_);
    }

    protected:
    void layoutSubviews() override;

    void tintColorDidChange() override;

    bool advanceAnimations(double timestamp) override;

    private:
    friend class NavigationController;
    friend class NavigationBarContentView;
    friend class NavigationItem;

    void navigationItemUpdatedLeftBarButtonItems(const NavigationItem &item, bool animated);

    void navigationItemUpdatedRightBarButtonItems(const NavigationItem &item, bool animated);

    // While no transition runs, a new scroll edge progress of the top item updates the content's
    // configuration, whose animate flag is `interactive`, the navigation controller's
    // _navigationBarLayoutIsInInteractiveScroll.
    void navigationItemUpdatedScrollEdgeProgress(const NavigationItem &item, bool interactive);

    // _updateContentForTopItem:backItem:animated:: the platters and items update with the toolbar
    // transaction when animated, without animation otherwise.
    void updateContentForTopItem(bool animated);
    void setManagedItems(std::vector<std::shared_ptr<NavigationItem>> items, bool transitioning);

    bool ownsButtonContent(const NavigationBarContentView *content) const;

    void beginButtonTransition(bool interactive, bool animated);

    void updateButtonInteraction(bool interactive);

    void endButtonInteraction(bool cancelled);

    void selectButtonContent(const std::shared_ptr<NavigationBarContentView> &content, bool animated);

    void setTransitionProgress(double progress);

    void completeTransition(bool completed);

    void activateBackButton();

    // Whether a bar button's current touch belongs to its menu (the long press clicked down, or
    // the touch presented the menu); the pop gestures never begin from such a touch.
    bool barButtonOwnsTouch() const {
        return barButtonTouchOwners_ > 0;
    }

    void setBarButtonOwnsTouch(bool owns);

    // When a pop begins, end the platters' flex contacts so the glass relaxes while the finger is still down.
    void cancelPlatterFlexContacts();

    // The large title row's height, as the navigation controller sets it from its content scroll
    // view, and whether the top item's inline title shows (only while the large title is folded).
    // During an interactive scroll the title animates; `scrollVelocity` is then the observed scroll
    // view's vertical velocity in points per second, which shapes the springs.
    void setLargeTitleHeight(
        double height, bool inlineTitleHidden, std::optional<double> scrollVelocity = std::nullopt
    );

    void ensureContent();

    void layoutPlatters();

    // Places each content's group for the platter in the platter's glass interaction view.
    void updatePlatterContentTransform(unsigned key);

    // Presents every item at its element's box and match appearance.
    void updateItemPresentations();

    // The glass interaction view of the platter `key`, which holds the platter's item content and its flex
    // glow, and the view that hosts the glass interaction views. Null when the platter does not exist.
    std::shared_ptr<View> glassInteractionView(unsigned key) const;

    std::shared_ptr<View> glassInteractionHostView() const;

    // Gives the container's glass one element per platter, as the platter is presented.
    void updatePlatterGlass();

    // Presents an item's menu out of the glass group that holds its view. The back button's menu
    // pivots on the whole back platter (UIKit's back button fills it), is offset 8 points from the
    // platter, and lets the presenting touch select without moving.
    bool presentMenu(
        const std::shared_ptr<BarButtonItem> &item, const std::shared_ptr<View> &view, bool backButton = false
    );

    // The back button's menu: one row per item below the top one, nearest first, built from the stack each
    // time it opens. Choosing a row pops to that item.
    bool presentBackMenu(const std::shared_ptr<View> &view);

    void dismissMenu(bool animated);

    // Hides or shows the glass of a platter group for one menu. Each menu hides its own group's glass
    // from its presentation to the end of its dismissal, and those spans overlap when a menu presents
    // while another is still dismissing, so the bar counts the menus hiding each group.
    void setMenuGlassHidden(unsigned key, bool hidden);

    struct ButtonAnimation;
    std::unique_ptr<ButtonAnimation> buttonAnimation_;
    std::vector<std::shared_ptr<NavigationItem>> items_;
    std::vector<std::shared_ptr<NavigationItem>> previousItems_;
    std::shared_ptr<NavigationBarContentView> content_;
    std::shared_ptr<NavigationBarContentView> outgoingContent_;
    std::shared_ptr<View> underGlassContainer_;
    std::shared_ptr<detail::navigationBar::PlatterContainerView> platterContainer_;
    bool transitionPush_ = true;
    std::map<unsigned, std::shared_ptr<detail::navigationBar::PlatformGlassInteractionView>> platters_;
    std::function<void()> backAction_;
    // Pops to the item's controller (_navigationBar:requestPopToItem:).
    std::function<void(const std::shared_ptr<NavigationItem> &)> popToItemAction_;
    // The synthesized back item whose menu the back button presents (_effectiveBackBarButtonItem).
    std::shared_ptr<BarButtonItem> backMenuItem_;
    bool compact_ = false;
    bool prefersLargeTitles_ = false;
    // The height of the large title row below the 54-point row; 0 while folded.
    double largeTitleHeight_ = 0;
    bool inlineTitleHidden_ = false;
    bool translucent_ = true;
    bool managed_ = false;
    double transitionProgress_ = 1;
    std::weak_ptr<detail::contextMenu::ContextMenuView> menuView_;
    unsigned barButtonTouchOwners_ = 0;
    // The number of menus hiding each platter group's glass (setMenuGlassHidden).
    std::map<unsigned, unsigned> menuGlassHiddenGroups_;
};
} // namespace uiui
