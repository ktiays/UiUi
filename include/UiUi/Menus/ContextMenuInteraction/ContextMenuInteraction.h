//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Interactions/Interaction.h"
#include "UiUi/Menus/ContextMenuConfiguration/ContextMenuConfiguration.h"
#include <memory>
#include <optional>
#include <vector>

namespace uiui {

class ContextMenuInteraction;

namespace detail::contextMenu {
class ClickPresentationInteraction;
class ContextMenuView;
struct GravityWellHandoff;

// The click interaction drivers a context menu interaction may use (_interactionDrivers).
enum class ClickInteractionDriverKind {
    // A sustained touch or primary pointer press.
    ActivationStyle,
    // A press of a remote or a keyboard. Not built (UiUi has no presses).
    Press,
    // A secondary click. Built.
    SecondaryClick,
    // A control's menu on touch down. UiUi's bar buttons emulate it.
    TouchDown,
    // A control's menu on a long press. UiUi's bar buttons emulate it.
    ControlLongPress,
};
} // namespace detail::contextMenu

// UIContextMenuInteraction.appearance: rich (a preview and the menu, from a long press) or compact (the
// menu alone, from a secondary click).
enum class ContextMenuInteractionAppearance { Unknown = 0, Rich = 1, Compact = 2 };

// UIContextMenuInteractionDelegate.
class ContextMenuInteractionDelegate {
    public:
    virtual ~ContextMenuInteractionDelegate() = default;

    // -contextMenuInteraction:configurationForMenuAtLocation:: the configuration to show at `location`, in
    // the interaction's view's coordinates, or null for no menu.
    virtual std::shared_ptr<ContextMenuConfiguration>
    configurationForMenuAtLocation(ContextMenuInteraction &interaction, ipr::Point location) = 0;

    // -contextMenuInteraction:willDisplayMenuForConfiguration:animator:.
    virtual void
    willDisplayMenu(ContextMenuInteraction &interaction, const ContextMenuConfiguration &configuration) {}

    // -contextMenuInteraction:willEndForConfiguration:animator:.
    virtual void willEnd(ContextMenuInteraction &interaction, const ContextMenuConfiguration &configuration) {
    }

    // -contextMenuInteraction:willPerformPreviewActionForMenuWithConfiguration:animator:.
    virtual void willPerformPreviewActionForMenu(
        ContextMenuInteraction &interaction, const ContextMenuConfiguration &configuration
    ) {}
};

class ContextMenuInteraction : public Interaction {
    public:
    // The delegate is held weakly.
    explicit ContextMenuInteraction(const std::shared_ptr<ContextMenuInteractionDelegate> &delegate);

    ~ContextMenuInteraction() override;

    std::shared_ptr<ContextMenuInteractionDelegate> delegate() const {
        return delegate_.lock();
    }

    // The active driver's location in `view` (the window's coordinates for null).
    std::optional<ipr::Point> locationInView(const std::shared_ptr<View> &view) const;

    // Compact while the active driver's style is 1 (the secondary click driver), rich otherwise.
    virtual ContextMenuInteractionAppearance menuAppearance() const;

    // Dismisses a presented menu.
    void dismissMenu();

    // The presented menu's container (a detail::contextMenu::ContextMenuView), for inspection; null
    // without a presented menu.
    std::shared_ptr<View> presentedMenuView() const;

    void didMoveToView(const std::shared_ptr<View> &view) override;

    protected:
    virtual std::shared_ptr<View> previewSourceAtLocation(ipr::Point location) const;

    virtual std::vector<std::shared_ptr<View>> secondaryPreviewSourcesAtLocation(ipr::Point location) const;

    void didMoveToWindow(
        const std::shared_ptr<Window> &oldWindow, const std::shared_ptr<Window> &newWindow
    ) override;

    virtual std::vector<detail::contextMenu::ClickInteractionDriverKind> interactionDrivers() const;

    // The click presentation interaction's drivers become those of `kinds` that UiUi builds (long-press
    // activation style and secondary click).
    void setDrivers(const std::vector<detail::contextMenu::ClickInteractionDriverKind> &kinds);

    // Presents a configuration once it has menu items. The compact menu attaches below the requested
    // location. Returns whether the menu was shown. Controls can override attachment to use their own bounds.
    virtual bool presentMenuForConfiguration(const std::shared_ptr<ContextMenuConfiguration> &configuration);

    // The configuration of a shown menu ends: the delegate's willEnd.
    void menuWillEnd(const std::shared_ptr<ContextMenuConfiguration> &configuration);

    private:
    class PresentationDelegate;
    friend class PresentationDelegate;

    // The delegate's configuration at the point becomes the pending configuration; the interaction begins
    // when there is one (the completion block is inferred).
    void interactionShouldBeginAtPoint(ipr::Point location, const std::function<void(bool)> &completion);

    // The pending configuration is presented (presentMenuForConfiguration), adopting `handoff` when present.
    bool presentForPendingConfiguration(detail::contextMenu::GravityWellHandoff handoff);

    // Made with the interaction's drivers on first use.
    const std::shared_ptr<detail::contextMenu::ClickPresentationInteraction> &presentationInteraction();

    std::weak_ptr<ContextMenuInteractionDelegate> delegate_;
    std::shared_ptr<PresentationDelegate> presentationDelegate_;
    std::shared_ptr<detail::contextMenu::ClickPresentationInteraction> presentationInteraction_;
    std::shared_ptr<ContextMenuConfiguration> pendingConfiguration_;
    std::unique_ptr<detail::contextMenu::GravityWellHandoff> pendingHandoff_;
    std::weak_ptr<detail::contextMenu::ContextMenuView> menuView_;
};

} // namespace uiui
