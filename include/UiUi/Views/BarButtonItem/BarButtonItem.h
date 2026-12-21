//
//  Created by ktiays on 2026/9/23.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Views/View/View.h"
#include "UiUi/Images/Image.h"
#include "UiUi/Menus/Action/Action.h"
#include "UiUi/Menus/Menu/Menu.h"
#include <functional>
#include <string>

namespace uiui {
class NavigationItem;
class NavigationBar;
class NavigationBarContentView;

// The order of menu elements relative to the element's source, the counterpart of
// UIContextMenuConfigurationElementOrder.
enum class MenuElementOrder { Automatic, Priority, Fixed };

class BarButtonItem : public std::enable_shared_from_this<BarButtonItem> {
    public:
    using Action = std::function<void()>;
    explicit BarButtonItem(std::string title = {}, Action action = {});

    const std::string &title() const {
        return title_;
    }

    void setTitle(std::string title);

    // The identifier a transition matches the item by before its other content.
    const std::string &identifier() const {
        return identifier_;
    }

    void setIdentifier(std::string identifier);

    bool isEnabled() const {
        return enabled_;
    }

    void setEnabled(bool enabled);

    std::shared_ptr<const Image> image() const {
        return image_;
    }

    void setImage(std::shared_ptr<const Image> image);

    std::shared_ptr<View> customView() const {
        return customView_;
    }

    void setCustomView(std::shared_ptr<View> view);

    void setAction(Action action);

    // Runs the primary action, then the target action. A disabled item does nothing.
    void performAction();

    // A copy of the menu. With no action and no primary action, a tap presents it;
    // otherwise a long press does.
    std::shared_ptr<Menu> menu() const {
        return menu_;
    }

    void setMenu(std::shared_ptr<Menu> menu);

    // A copy of the action. A non-system item adopts its nonempty title and its image.
    std::shared_ptr<uiui::Action> primaryAction() const {
        return primaryAction_;
    }

    void setPrimaryAction(std::shared_ptr<uiui::Action> action);

    // True when a tap presents the menu instead of performing an action.
    bool menuIsPrimary() const;

    // With a primary menu, the menu keeps one selected leaf and the item shows its title and image.
    bool changesSelectionAsPrimaryAction() const {
        return changesSelectionAsPrimaryAction_;
    }

    void setChangesSelectionAsPrimaryAction(bool changes);

    MenuElementOrder preferredMenuElementOrder() const {
        return preferredMenuElementOrder_;
    }

    void setPreferredMenuElementOrder(MenuElementOrder order) {
        preferredMenuElementOrder_ = order;
    }

    bool hidesSharedBackground() const {
        return hidesSharedBackground_;
    }

    void setHidesSharedBackground(bool hidden);

    // Whether the item may share a glass platter with adjacent items, as UIBarButtonItem.sharesBackground.
    // True by default.
    bool sharesBackground() const {
        return sharesBackground_;
    }

    void setSharesBackground(bool shares);

    // The item takes a platter of its own when it hides the shared background, does not share it, or shows
    // a title without an image or a custom view. UiUi items have no prominent style or close system item,
    // the other two cases, and an empty title is no title.
    bool requiresOwnSection() const;

    private:
    friend class NavigationItem;
    friend class NavigationBar;
    friend class NavigationBarContentView;
    struct MenuObserver {
        std::weak_ptr<View> owner;
        std::function<void(const std::shared_ptr<Menu> &)> handler;
    };

    void observe(const std::shared_ptr<View> &view);

    void observeMenu(
        const std::shared_ptr<View> &owner,
        std::function<void(const std::shared_ptr<Menu> &)> handler
    );

    void invalidate();

    void performActionWithSender(const std::shared_ptr<Responder> &sender);

    void updateForAutomaticSelection();

    std::shared_ptr<Menu> menu_;
    std::shared_ptr<uiui::Action> primaryAction_;
    MenuElementOrder preferredMenuElementOrder_ = MenuElementOrder::Automatic;
    bool changesSelectionAsPrimaryAction_ = false;
    std::string title_;
    std::string identifier_;
    Action action_;
    std::shared_ptr<const Image> image_;
    std::shared_ptr<View> customView_;
    std::vector<std::weak_ptr<View>> observers_;
    std::vector<MenuObserver> menuObservers_;
    bool enabled_ = true;
    bool hidesSharedBackground_ = false;
    bool sharesBackground_ = true;
};
} // namespace uiui
