//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Source/Menus/ContextMenuInteraction/Internal/ClickInteractionDriver/ClickInteractionDriver.h"
#include "Source/Menus/ContextMenuInteraction/Internal/GravityWellEffect/GravityWellEffect.h"
#include <vector>

namespace uiui::detail::contextMenu {

class ClickPresentationInteraction;

class ClickPresentationInteractionDelegate {
    public:
    virtual ~ClickPresentationInteractionDelegate() = default;

    // Asks for a configuration at `location` and answers whether the interaction begins.
    virtual void
    interactionShouldBeginAtPoint(ipr::Point location, const std::function<void(bool)> &completion) = 0;

    // The primary view to lift in a GravityWellEffect for a rich click driver.
    virtual std::shared_ptr<View>
    previewSourceForClickPresentationInteraction(ClickPresentationInteraction &interaction) {
        return nullptr;
    }

    // Optional secondary selected views attracted toward the primary view during highlight.
    virtual std::vector<std::shared_ptr<View>>
    secondaryPreviewSourcesForClickPresentationInteraction(ClickPresentationInteraction &interaction) {
        return {};
    }

    // Presents the pending configuration, optionally adopting a live GravityWellHandoff. Returns true if
    // a presentation began.
    virtual bool presentForClickPresentationInteraction(
        ClickPresentationInteraction &interaction, GravityWellHandoff handoff
    ) = 0;

    // The active driver ended.
    virtual void clickPresentationInteractionEnded(ClickPresentationInteraction &interaction) {}
};

// _UIClickPresentationInteraction: owns the click drivers (long press and secondary click), runs the
// highlight GravityWellEffect during sustained presses, hands off live platters on presentation, and
// springs back on early release or cancellation.
class ClickPresentationInteraction final : public ClickInteractionDriverDelegate,
                                           public std::enable_shared_from_this<ClickPresentationInteraction> {
    public:
    static std::shared_ptr<ClickPresentationInteraction>
    create(const std::shared_ptr<ClickPresentationInteractionDelegate> &delegate);

    ~ClickPresentationInteraction() override;

    // The drivers (_interactionDrivers of the owner). Each one's delegate becomes the receiver.
    void setDrivers(std::vector<std::shared_ptr<ClickInteractionDriver>> drivers);

    const std::vector<std::shared_ptr<ClickInteractionDriver>> &drivers() const {
        return drivers_;
    }

    // The interaction's view: each driver's view.
    void setView(const std::shared_ptr<View> &view);

    // Cancels any active driver and tears down any running highlight effect immediately.
    void cancelInteraction();

    // Notifies the interaction that its presented menu finished dismissing.
    void presentationDidDismiss();

    // The active driver's style, or the fallback style (0 for UiUi) without an active driver.
    unsigned activatedDriverStyle() const;

    // The active driver's location in `view`.
    std::optional<ipr::Point> locationInView(const std::shared_ptr<View> &view) const;

    const std::shared_ptr<GravityWellEffect> &activeEffect() const {
        return activeEffect_;
    }

    void clickDriverShouldBegin(
        ClickInteractionDriver &driver,
        const std::function<void(ClickInteractionDriverBeginResult)> &completion
    ) override;

    void clickDriverDidUpdateHighlightProgress(ClickInteractionDriver &driver, double progress) override;

    void
    clickDriverDidPerformEvent(ClickInteractionDriver &driver, ClickInteractionDriverEvent event) override;

    private:
    enum class State { Possible, Highlighting, Presented };

    ClickPresentationInteraction() = default;

    void beginHighlightEffectIfNeeded(ClickInteractionDriver &driver);

    void endHighlightEffect(bool animated);

    std::weak_ptr<ClickPresentationInteractionDelegate> delegate_;
    std::vector<std::shared_ptr<ClickInteractionDriver>> drivers_;
    std::weak_ptr<ClickInteractionDriver> activeDriver_;
    std::weak_ptr<View> view_;
    std::shared_ptr<GravityWellEffect> activeEffect_;
    State state_ = State::Possible;
};

} // namespace uiui::detail::contextMenu
