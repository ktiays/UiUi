//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/Button/Button.h"
#include <functional>
#include <memory>

namespace uiui {
class Timer;
class ContextMenuInteractionDelegate;
}

namespace uiui::detail::contextMenu {
class VariableGestureContextMenuInteraction;
}

namespace uiui::detail::navigationBar {
class ItemButton final : public Button {
    public:
    enum class MenuTrigger { None, TouchDown, LongPress };

    ItemButton();

    ~ItemButton() override;

    // The trigger also decides the button's context menu interaction (updateContextMenuEnabled).
    void setMenuTrigger(MenuTrigger trigger);

    MenuTrigger menuTrigger() const {
        return menuTrigger_;
    }

    // Presents the menu; returns false when no menu was shown.
    void setMenuPresenter(std::function<bool(ItemButton &)> presenter) {
        presenter_ = std::move(presenter);
    }

    // The button's context menu interaction, present while the button has a menu. Only its secondary click
    // driver is UiUi's: a secondary click (or Control-click) on a button whose menu is not its primary
    // action presents the menu through the menu presenter, anchored as the long press presents it (the
    // control styles the menu against itself). A primary menu's interaction presents on touch down and has
    // no secondary click driver. Null without a menu.
    const std::shared_ptr<contextMenu::VariableGestureContextMenuInteraction> &
    contextMenuInteraction() const {
        return contextMenuInteraction_;
    }

    // Keeps the button highlighted while its menu is shown, from the presentation until the menu begins to
    // dismiss.
    void setHoldsMenuPresentation(bool holds);

    // Called when the button's current touch starts or stops belonging to its menu: after the long
    // press clicks down, or once the touch presented the menu. Such a touch never becomes a pop.
    void setTouchOwnershipHandler(std::function<void(bool)> handler) {
        ownershipHandler_ = std::move(handler);
    }

    // How far the button's slot in its glass group reaches beyond its frame: its hit area.
    void setSlotOutsets(EdgeInsets outsets) {
        slotOutsets_ = outsets;
    }

    bool pointInside(ipr::Point point) const override;

    std::shared_ptr<PointerRegion> pointerInteractionRegionForRequest(
        PointerInteraction &interaction,
        const PointerRegionRequest &request,
        const std::shared_ptr<PointerRegion> &defaultRegion
    ) override;

    // The visual provider's pointer shape in the preview's container, with a lift effect when the provider
    // lifts (its preview's background clear), else a highlight effect. The provider is the Swift
    // ButtonBarButtonVisualProvider: it lifts a selected button, and its shape is a capsule around the
    // title label or the image view, padded by 10 points horizontally and
    // 4 vertically, at least 37 points tall, and square when narrower than tall or when it is the single
    // image item of its platter. A selected button's indicator shape and the back button's padding and
    // clipping are not built: UiUi's item buttons do not mark the back button.
    std::optional<PointerStyle> pointerInteractionStyleForRegion(
        PointerInteraction &interaction, const std::shared_ptr<PointerRegion> &region
    ) override;

    bool enableMonochromaticTreatmentOnImageAndTitle() const {
        return enableMonochromaticTreatmentOnImageAndTitle_;
    }

    // A change updates the image and title views. The owner decides it as the bar button's visual provider
    // does: the item enabled, not selected, not filled with an adjusted tint, and without a tint color of
    // its own.
    void setEnableMonochromaticTreatmentOnImageAndTitle(bool enable);

    protected:
    void traitCollectionDidChange(const TraitCollection &previous) override;

    bool beginTracking(const std::shared_ptr<Touch> &touch, const Event &event) override;

    // A touch stays inside within 15 points of the slot, for leaving and returning alike.
    bool pointMostlyInside(ipr::Point point, const Event *event) const override;

    // A touch that presented the menu never also performs the item's action.
    void sendActionsForEvents(ControlEvent events, const Event *event) override;

    bool continueTracking(const std::shared_ptr<Touch> &touch, const Event &event) override;

    void endTracking(const std::shared_ptr<Touch> &touch, const Event &event) override;

    void cancelTracking(const Event *event) override;

    bool advanceAnimations(double timestamp) override;

    void stateDidChange() override;

    private:
    void updateMonochromaticTreatment();

    void setOwnsTouch(bool owns);

    void updateContextMenuEnabled();

    void presentMenu();

    // The click driver's allowable movement: 10 points on each axis, 20 once the click interaction has
    // begun.
    bool longPressIsValid(const std::shared_ptr<Touch> &touch) const;

    bool touchDownIsValid(const std::shared_ptr<Touch> &touch) const;

    double activationDelay() const;

    void activationDelayHandler();

    void cancelActivationDelay();

    ipr::Rect slotRect() const;

    EdgeInsets slotOutsets_;
    MenuTrigger menuTrigger_ = MenuTrigger::None;
    std::function<bool(ItemButton &)> presenter_;
    std::shared_ptr<ContextMenuInteractionDelegate> contextMenuDelegate_;
    std::shared_ptr<contextMenu::VariableGestureContextMenuInteraction> contextMenuInteraction_;
    std::shared_ptr<Touch> touch_;
    // _activationDelay: the touch-down trigger's delay, a timer of the window's event dispatcher.
    std::shared_ptr<Timer> activationDelay_;
    ipr::Point initialLocation_;
    double holdStart_ = -1;
    bool holding_ = false;
    // The long press passed its click-down duration: a lift presents the menu.
    bool clickedDown_ = false;
    // The touch-down recognizer is possible: it recognizes or fails when the touch ends.
    bool touchDownPossible_ = false;
    bool presentedByTouch_ = false;
    bool holdsMenuPresentation_ = false;
    bool ownsTouch_ = false;
    std::function<void(bool)> ownershipHandler_;
    bool enableMonochromaticTreatmentOnImageAndTitle_ = false;
};
} // namespace uiui::detail::navigationBar
