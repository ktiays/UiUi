//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Menus/ContextMenuInteraction/ContextMenuInteraction.h"
#include "Source/Menus/ContextMenu/Internal/ContextMenuView.h"
#include "Source/Menus/ContextMenuInteraction/Internal/ClickPresentationInteraction/ClickPresentationInteraction.h"
#include "Source/Menus/ContextMenuInteraction/Internal/GravityWellEffect/GravityWellEffect.h"
#include "Source/Menus/ContextMenuInteraction/Internal/LongPressTimeoutClickInteractionDriver/LongPressTimeoutClickInteractionDriver.h"
#include "Source/Menus/ContextMenuInteraction/Internal/MorphingPlatterView/MorphingPlatterView.h"
#include "Source/Menus/ContextMenuInteraction/Internal/SecondaryClickClickInteractionDriver/SecondaryClickClickInteractionDriver.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Views/View/View.h"

namespace uiui {

// The click presentation interaction's delegate: the interaction itself in UIKit. UiUi forwards through
// this object, which the click presentation interaction holds weakly.
class ContextMenuInteraction::PresentationDelegate final
    : public detail::contextMenu::ClickPresentationInteractionDelegate {
    public:
    explicit PresentationDelegate(ContextMenuInteraction &owner) : owner_(&owner) {}

    void
    interactionShouldBeginAtPoint(ipr::Point location, const std::function<void(bool)> &completion) override {
        if (!owner_) {
            completion(false);
            return;
        }
        owner_->interactionShouldBeginAtPoint(location, completion);
    }

    std::shared_ptr<View> previewSourceForClickPresentationInteraction(
        detail::contextMenu::ClickPresentationInteraction &interaction
    ) override {
        if (!owner_) {
            return nullptr;
        }
        const auto location = interaction.locationInView(owner_->view());
        return location ? owner_->previewSourceAtLocation(*location) : nullptr;
    }

    std::vector<std::shared_ptr<View>> secondaryPreviewSourcesForClickPresentationInteraction(
        detail::contextMenu::ClickPresentationInteraction &interaction
    ) override {
        if (!owner_) {
            return {};
        }
        const auto location = interaction.locationInView(owner_->view());
        return location ? owner_->secondaryPreviewSourcesAtLocation(*location)
                        : std::vector<std::shared_ptr<View>>{};
    }

    bool presentForClickPresentationInteraction(
        detail::contextMenu::ClickPresentationInteraction &, detail::contextMenu::GravityWellHandoff handoff
    ) override {
        if (!owner_) {
            handoff.tearDownAll();
            return false;
        }
        return owner_->presentForPendingConfiguration(std::move(handoff));
    }

    void clickPresentationInteractionEnded(detail::contextMenu::ClickPresentationInteraction &) override {
        if (owner_) {
            owner_->pendingConfiguration_.reset();
        }
    }

    ContextMenuInteraction *owner_ = nullptr;
};

ContextMenuInteraction::ContextMenuInteraction(
    const std::shared_ptr<ContextMenuInteractionDelegate> &delegate
)
    : delegate_(delegate), presentationDelegate_(std::make_shared<PresentationDelegate>(*this)) {}

ContextMenuInteraction::~ContextMenuInteraction() {
    presentationDelegate_->owner_ = nullptr;
    if (pendingHandoff_) {
        pendingHandoff_->tearDownAll();
        pendingHandoff_.reset();
    }
    if (presentationInteraction_) {
        presentationInteraction_->setView(nullptr);
    }
}

const std::shared_ptr<detail::contextMenu::ClickPresentationInteraction> &
ContextMenuInteraction::presentationInteraction() {
    if (!presentationInteraction_) {
        presentationInteraction_ =
            detail::contextMenu::ClickPresentationInteraction::create(presentationDelegate_);
        setDrivers(interactionDrivers());
    }
    return presentationInteraction_;
}

std::vector<detail::contextMenu::ClickInteractionDriverKind>
ContextMenuInteraction::interactionDrivers() const {
    using Kind = detail::contextMenu::ClickInteractionDriverKind;
    return {Kind::ActivationStyle, Kind::Press, Kind::SecondaryClick};
}

void ContextMenuInteraction::setDrivers(
    const std::vector<detail::contextMenu::ClickInteractionDriverKind> &kinds
) {
    std::vector<std::shared_ptr<detail::contextMenu::ClickInteractionDriver>> drivers;
    for (const auto kind : kinds) {
        if (kind == detail::contextMenu::ClickInteractionDriverKind::ActivationStyle) {
            drivers.push_back(detail::contextMenu::LongPressTimeoutClickInteractionDriver::create());
        } else if (kind == detail::contextMenu::ClickInteractionDriverKind::SecondaryClick) {
            drivers.push_back(detail::contextMenu::SecondaryClickClickInteractionDriver::create());
        }
    }
    presentationInteraction()->setDrivers(std::move(drivers));
}

void ContextMenuInteraction::didMoveToView(const std::shared_ptr<View> &view) {
    presentationInteraction()->setView(view);
    if (!view) {
        pendingConfiguration_.reset();
        if (pendingHandoff_) {
            pendingHandoff_->tearDownAll();
            pendingHandoff_.reset();
        }
        dismissMenu();
    }
}

void ContextMenuInteraction::didMoveToWindow(
    const std::shared_ptr<Window> &, const std::shared_ptr<Window> &window
) {
    if (!window) {
        if (presentationInteraction_) {
            presentationInteraction_->cancelInteraction();
        }
        pendingConfiguration_.reset();
        if (pendingHandoff_) {
            pendingHandoff_->tearDownAll();
            pendingHandoff_.reset();
        }
        dismissMenu();
    }
}

std::shared_ptr<View> ContextMenuInteraction::previewSourceAtLocation(ipr::Point) const {
    return view();
}

std::vector<std::shared_ptr<View>>
ContextMenuInteraction::secondaryPreviewSourcesAtLocation(ipr::Point) const {
    return {};
}

std::optional<ipr::Point> ContextMenuInteraction::locationInView(const std::shared_ptr<View> &view) const {
    if (!presentationInteraction_) {
        return ipr::Point{};
    }
    return presentationInteraction_->locationInView(view);
}

ContextMenuInteractionAppearance ContextMenuInteraction::menuAppearance() const {
    const auto style = presentationInteraction_ ? presentationInteraction_->activatedDriverStyle() : 0;
    return style == 1 ? ContextMenuInteractionAppearance::Compact : ContextMenuInteractionAppearance::Rich;
}

void ContextMenuInteraction::dismissMenu() {
    pendingConfiguration_.reset();
    if (presentationInteraction_) {
        presentationInteraction_->cancelInteraction();
    }
    if (const auto menuView = menuView_.lock()) {
        menuView->dismiss(detail::contextMenu::DismissalReason::Programmatic, false);
    }
}

std::shared_ptr<View> ContextMenuInteraction::presentedMenuView() const {
    return menuView_.lock();
}

void ContextMenuInteraction::interactionShouldBeginAtPoint(
    ipr::Point location, const std::function<void(bool)> &completion
) {
    const auto delegate = delegate_.lock();
    pendingConfiguration_ = delegate ? delegate->configurationForMenuAtLocation(*this, location) : nullptr;
    completion(pendingConfiguration_ != nullptr);
}

bool ContextMenuInteraction::presentForPendingConfiguration(detail::contextMenu::GravityWellHandoff handoff) {
    const auto configuration = pendingConfiguration_;
    if (!configuration) {
        handoff.tearDownAll();
        return false;
    }
    const auto lifetime = shared_from_this();
    pendingHandoff_ = std::make_unique<detail::contextMenu::GravityWellHandoff>(std::move(handoff));
    const bool shown = presentMenuForConfiguration(configuration);
    if (pendingHandoff_) {
        pendingHandoff_->tearDownAll();
        pendingHandoff_.reset();
    }
    if (shown) {
        pendingConfiguration_.reset();
    }
    return shown;
}

bool ContextMenuInteraction::presentMenuForConfiguration(
    const std::shared_ptr<ContextMenuConfiguration> &configuration
) {
    const auto menu = configuration->actionProvider() ? configuration->actionProvider()({}) : nullptr;
    if (!menu || menu->children().empty()) {
        return false;
    }
    const auto owner = view();
    const auto window = owner ? owner->window() : nullptr;
    if (!window) {
        return false;
    }
    const auto location = locationInView(owner);
    const auto point = location ? owner->convertPointToView(*location, window) : std::nullopt;
    if (!point) {
        return false;
    }
    if (const auto previous = menuView_.lock()) {
        previous->dismiss(detail::contextMenu::DismissalReason::Programmatic, false);
    }

    const bool isRich = menuAppearance() != ContextMenuInteractionAppearance::Compact;
    detail::contextMenu::ContextMenuSource source;
    source.attachmentPoint = *point;
    source.groupRect = {point->x, point->y, 0, 0};
    source.isRichPresentation = isRich;

    const auto weak = std::weak_ptr(std::static_pointer_cast<ContextMenuInteraction>(shared_from_this()));
    if (isRich) {
        source.preview.emplace();
        std::unique_ptr<detail::contextMenu::GravityWellHandoff> handoff = std::move(pendingHandoff_);
        std::shared_ptr<View> preview =
            handoff && handoff->primaryPlatter ? handoff->primaryPlatter->sourceView() : nullptr;
        if (!preview && location) {
            preview = previewSourceAtLocation(*location);
        }
        if (preview && preview->window() == window) {
            const auto bounds = preview->bounds();
            const auto center = preview->convertPointToView(
                {bounds.origin.x + bounds.size.width / 2, bounds.origin.y + bounds.size.height / 2}, window
            );
            if (!center) {
                if (handoff) {
                    handoff->tearDownAll();
                }
                return false;
            }
            source.preview = preview;
            source.groupRect = {
                center->x - bounds.size.width / 2,
                center->y - bounds.size.height / 2,
                bounds.size.width,
                bounds.size.height
            };
            if (handoff) {
                source.handedOffPlatter = std::move(handoff->primaryPlatter);
                source.handedOffPlatterState = handoff->primaryState;
                source.secondaryPlatters = std::move(handoff->secondaryPlatters);
            } else if (location) {
                const auto secondaries = secondaryPreviewSourcesAtLocation(*location);
                for (const auto &secondary : secondaries) {
                    if (!secondary || secondary->window() != window) {
                        continue;
                    }
                    auto platter = detail::contextMenu::MorphingPlatterView::createForPresentation(secondary);
                    if (!platter) {
                        continue;
                    }
                    auto state = platter->prepareForHandOff();
                    source.secondaryPlatters.push_back({std::move(platter), state});
                }
            }
            if (configuration->previewProvider()) {
                source.expandedPreview = configuration->previewProvider()();
            }
        } else if (handoff) {
            handoff->tearDownAll();
        }
        source.onPreviewAction = [weak, configuration] {
            if (const auto self = weak.lock()) {
                if (const auto delegate = self->delegate_.lock()) {
                    delegate->willPerformPreviewActionForMenu(*self, *configuration);
                }
            }
        };
    }

    source.itemRect = source.groupRect;
    source.rightToLeft =
        owner->effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
    source.sender = owner;
    auto menuView = std::make_shared<detail::contextMenu::ContextMenuView>(menu, std::move(source));
    menuView->setWillDismiss([weak, configuration] {
        if (const auto self = weak.lock()) {
            self->menuWillEnd(configuration);
        }
    });
    menuView->setDidDismiss([weak, shown = std::weak_ptr(menuView)] {
        if (const auto self = weak.lock(); self && self->menuView_.lock() == shown.lock()) {
            self->menuView_.reset();
            if (self->presentationInteraction_) {
                self->presentationInteraction_->presentationDidDismiss();
            }
        }
    });
    if (const auto delegate = delegate_.lock()) {
        delegate->willDisplayMenu(*this, *configuration);
    }
    if (owner->window() != window || view() != owner) {
        menuWillEnd(configuration);
        return false;
    }
    menuView_ = menuView;
    window->addSubview(menuView);
    menuView->setFrame(window->bounds());
    menuView->present(true);
    return true;
}

void ContextMenuInteraction::menuWillEnd(const std::shared_ptr<ContextMenuConfiguration> &configuration) {
    if (const auto delegate = delegate_.lock(); delegate && configuration) {
        delegate->willEnd(*this, *configuration);
    }
}

} // namespace uiui
