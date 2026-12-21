//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/NavigationBar/Internal/ItemButton.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Events/Timer/Timer.h"
#include "UiUi/Events/Touch.h"
#include "UiUi/Interactions/PointerInteraction/PointerInteraction.h"
#include "Source/Interactions/PointerInteraction/Internal/PointerGeometry.h"
#include "UiUi/Views/ScrollView/ScrollView.h"
#include "Source/Menus/ContextMenuInteraction/Internal/VariableGestureContextMenuInteraction/VariableGestureContextMenuInteraction.h"
#include <cmath>

namespace uiui::detail::navigationBar {
namespace {
constexpr double clickDownDuration = 0.4;
constexpr double longPressDuration = 0.5;
constexpr double longPressAllowableMovement = 10;
constexpr double longPressBegunAllowableMovement = 20;
constexpr double longPressBeginDelay = 0.15;
constexpr double touchDownActivationDelay = 0.15;
constexpr double scrollingTouchDownActivationDelay = 0.3;
constexpr double touchDownAllowableMovement = 10;

// The button as its context menu interaction's delegate: -[UIButton
// contextMenuInteraction:configurationForMenuAtLocation:] answers a configuration while the button has a
// menu (UiUi: while the bar gave it a menu trigger). The bar builds the menu when it presents it.
class ItemButtonContextMenuDelegate final : public ContextMenuInteractionDelegate {
    public:
    explicit ItemButtonContextMenuDelegate(std::weak_ptr<ItemButton> button) : button_(std::move(button)) {}

    std::shared_ptr<ContextMenuConfiguration>
    configurationForMenuAtLocation(ContextMenuInteraction &, ipr::Point) override {
        const auto button = button_.lock();
        if (!button || button->menuTrigger() == ItemButton::MenuTrigger::None) {
            return nullptr;
        }
        return ContextMenuConfiguration::create({}, {});
    }

    private:
    std::weak_ptr<ItemButton> button_;
};
} // namespace

ItemButton::ItemButton() : Button(ButtonType::System) {
    // UINavigationButton's initializer enables its pointer interaction; UiUi's bar buttons take the same
    // default.
    enablePointerInteractionWhenCreated();
}

std::shared_ptr<PointerRegion> ItemButton::pointerInteractionRegionForRequest(
    PointerInteraction &interaction, const PointerRegionRequest &, const std::shared_ptr<PointerRegion> &
) {
    const auto view = interaction.view();
    if (!view) {
        return nullptr;
    }
    const auto slot = slotRect();
    const auto origin = convertPointToView(slot.origin, view);
    if (!origin) {
        return nullptr;
    }
    return PointerRegion::regionWithRect({origin->x, origin->y, slot.size.width, slot.size.height});
}

std::optional<PointerStyle>
ItemButton::pointerInteractionStyleForRegion(PointerInteraction &, const std::shared_ptr<PointerRegion> &) {
    const auto container = superview();
    if (!container) {
        return std::nullopt;
    }
    const auto self = std::static_pointer_cast<ItemButton>(shared_from_this());
    const auto rect = bounds();
    const ipr::Point localCenter{
        rect.origin.x + rect.size.width * 0.5, rect.origin.y + rect.size.height * 0.5
    };
    PreviewTarget target;
    target.container = container;
    target.center = convertPointToView(localCenter, container).value_or(center());
    TargetedPreview preview(self, {}, target);
    constexpr double horizontalPadding = 10;
    constexpr double verticalPadding = 4;
    constexpr double minimumHeight = 37;
    ipr::Rect content;
    bool hasTitle = false;
    if (const auto label = titleLabel(); label && label->superview() && !label->isHidden() &&
                                         label->bounds().size.width > 0 && currentTitle()) {
        content =
            detail::pointerInteraction::convertRect(*label, label->bounds(), self).value_or(ipr::Rect{});
        hasTitle = true;
    } else if (const auto image = imageView(); image && image->superview() && currentImage()) {
        content =
            detail::pointerInteraction::convertRect(*image, image->bounds(), self).value_or(ipr::Rect{});
    }
    if (content.size.width <= 0 && content.size.height <= 0) {
        return std::nullopt;
    }
    double x = content.origin.x - horizontalPadding;
    double y = content.origin.y - verticalPadding;
    double width = content.size.width + horizontalPadding * 2;
    double height = content.size.height + verticalPadding * 2;
    if (height < minimumHeight) {
        y -= (minimumHeight - height) * 0.5;
        height = minimumHeight;
    }
    const bool square = !hasTitle;
    if (width < height || square) {
        x -= (height - width) * 0.5;
        width = height;
    }
    const auto origin = convertPointToView({x, y}, container);
    if (!origin) {
        return std::nullopt;
    }
    const auto shape = PointerShape::capsuleShapeWithRect({origin->x, origin->y, width, height});
    // -shouldLift: a selected button lifts; its preview's background becomes clear.
    if (isSelected()) {
        preview.parameters().backgroundColor = Color(0, 0, 0, 0);
        return PointerStyle::styleWithEffect(PointerLiftEffect::effectWithPreview(preview), shape);
    }
    return PointerStyle::styleWithEffect(PointerHighlightEffect::effectWithPreview(preview), shape);
}

void ItemButton::setMenuTrigger(MenuTrigger trigger) {
    menuTrigger_ = trigger;
    updateContextMenuEnabled();
}

void ItemButton::updateContextMenuEnabled() {
    if (menuTrigger_ == MenuTrigger::None) {
        if (contextMenuInteraction_) {
            removeInteraction(contextMenuInteraction_);
            contextMenuInteraction_.reset();
        }
        return;
    }
    if (!contextMenuInteraction_) {
        const auto weak = std::weak_ptr(std::static_pointer_cast<ItemButton>(shared_from_this()));
        contextMenuDelegate_ = std::make_shared<ItemButtonContextMenuDelegate>(weak);
        contextMenuInteraction_ = std::make_shared<contextMenu::VariableGestureContextMenuInteraction>(
            contextMenuDelegate_, [weak] {
                const auto button = weak.lock();
                return button && button->presenter_ && button->presenter_(*button);
            }
        );
        addInteraction(contextMenuInteraction_);
    }
    contextMenuInteraction_->setPresentOnTouchDown(menuTrigger_ == MenuTrigger::TouchDown);
}

void ItemButton::setEnableMonochromaticTreatmentOnImageAndTitle(bool enable) {
    if (enable == enableMonochromaticTreatmentOnImageAndTitle_) {
        return;
    }
    enableMonochromaticTreatmentOnImageAndTitle_ = enable;
    updateMonochromaticTreatment();
}

void ItemButton::traitCollectionDidChange(const TraitCollection &previous) {
    Button::traitCollectionDidChange(previous);
    if (previous.suggestedMonochromaticTreatment != traitCollection().suggestedMonochromaticTreatment) {
        updateMonochromaticTreatment();
    }
}

// The title label and the image view take the treatment the button's traits suggest (-1, unspecified,
// as none) and are suppressed unless the button enables it. The disabled image color is the button's
// own disabled tint here (Button::layoutSubviews), as -_updateImageView's _setImageColor:forState: sets.
void ItemButton::updateMonochromaticTreatment() {
    const auto treatment =
        traitCollection().suggestedMonochromaticTreatment.value_or(MonochromaticTreatment::None);
    for (const std::shared_ptr<View> view :
         {std::static_pointer_cast<View>(imageView()), std::static_pointer_cast<View>(titleLabel())}) {
        view->setPreferredMonochromaticTreatment(treatment);
        view->setSuppressMonochromaticTreatment(!enableMonochromaticTreatmentOnImageAndTitle_);
    }
    // The image is drawn by the image view itself while it renders with the treatment.
    invalidateContent();
}

ItemButton::~ItemButton() {
    if (activationDelay_) {
        activationDelay_->invalidate();
    }
    if (ownsTouch_ && ownershipHandler_) {
        ownershipHandler_(false);
    }
}

ipr::Rect ItemButton::slotRect() const {
    const auto area = bounds();
    return {
        area.origin.x - slotOutsets_.left,
        area.origin.y - slotOutsets_.top,
        area.size.width + slotOutsets_.left + slotOutsets_.right,
        area.size.height + slotOutsets_.top + slotOutsets_.bottom,
    };
}

bool ItemButton::pointInside(ipr::Point point) const {
    const auto slot = slotRect();
    return point.x >= slot.origin.x && point.x < slot.origin.x + slot.size.width &&
           point.y >= slot.origin.y && point.y < slot.origin.y + slot.size.height;
}

bool ItemButton::pointMostlyInside(ipr::Point point, const Event *event) const {
    const auto touch = event ? event->firstTouchForView(*this) : nullptr;
    if (touch && touch->type() == PointerKind::Mouse) {
        return Button::pointMostlyInside(point, event);
    }
    constexpr double tolerance = 15;
    const auto slot = slotRect();
    return point.x >= slot.origin.x - tolerance && point.x < slot.origin.x + slot.size.width + tolerance &&
           point.y >= slot.origin.y - tolerance && point.y < slot.origin.y + slot.size.height + tolerance;
}

void ItemButton::presentMenu() {
    cancelActivationDelay();
    holding_ = false;
    clickedDown_ = false;
    holdStart_ = -1;
    touchDownPossible_ = false;
    const bool held = isTracking();
    if (presenter_ && presenter_(*this)) {
        presentedByTouch_ = true;
        if (held) {
            if (const auto dispatcher = EventDispatcher::eventDispatcherForView(*this)) {
                dispatcher->runTouchContinuationActions();
            }
        }
    }
    setOwnsTouch(false);
}

void ItemButton::setOwnsTouch(bool owns) {
    if (ownsTouch_ == owns) {
        return;
    }
    ownsTouch_ = owns;
    if (ownershipHandler_) {
        ownershipHandler_(owns);
    }
}

void ItemButton::setHoldsMenuPresentation(bool holds) {
    if (holdsMenuPresentation_ == holds) {
        return;
    }
    holdsMenuPresentation_ = holds;
    if (holds) {
        setHighlighted(true);
    } else if (!isTracking() || !presentedByTouch_) {
        setHighlighted(isTracking() && isTouchInside());
    }
}

void ItemButton::stateDidChange() {
    if (holdsMenuPresentation_ && !isHighlighted() && isEnabled()) {
        setHighlighted(true);
        return;
    }
    Button::stateDidChange();
}

bool ItemButton::longPressIsValid(const std::shared_ptr<Touch> &touch) const {
    const auto window = this->window();
    const auto location = window && touch ? touch->locationInView(window) : std::nullopt;
    const bool begun = touch && holdStart_ >= 0 && touch->timestamp() - holdStart_ >= longPressBeginDelay;
    const double allowance = begun ? longPressBegunAllowableMovement : longPressAllowableMovement;
    return location && std::abs(location->x - initialLocation_.x) <= allowance &&
           std::abs(location->y - initialLocation_.y) <= allowance;
}

double ItemButton::activationDelay() const {
    for (auto view = superview(); view; view = view->superview()) {
        if (std::dynamic_pointer_cast<ScrollView>(view)) {
            return scrollingTouchDownActivationDelay;
        }
    }
    return touchDownActivationDelay;
}

bool ItemButton::touchDownIsValid(const std::shared_ptr<Touch> &touch) const {
    const auto window = this->window();
    const auto location = window && touch ? touch->locationInView(window) : std::nullopt;
    const auto local =
        touch ? touch->locationInView(std::const_pointer_cast<View>(shared_from_this())) : std::nullopt;
    if (!location || !local) {
        return false;
    }
    if (std::abs(location->x - initialLocation_.x) > touchDownAllowableMovement ||
        std::abs(location->y - initialLocation_.y) > touchDownAllowableMovement) {
        return false;
    }
    return pointInside(*local);
}

bool ItemButton::beginTracking(const std::shared_ptr<Touch> &touch, const Event &event) {
    presentedByTouch_ = false;
    holding_ = false;
    clickedDown_ = false;
    touchDownPossible_ = false;
    holdStart_ = -1;
    touch_.reset();
    if (!Button::beginTracking(touch, event)) {
        return false;
    }
    if (menuTrigger_ == MenuTrigger::None) {
        return true;
    }
    const auto window = this->window();
    initialLocation_ = window ? touch->locationInView(window).value_or(ipr::Point{}) : ipr::Point{};
    touch_ = touch;
    touchDownPossible_ = menuTrigger_ == MenuTrigger::TouchDown;
    holding_ = true;
    // The delay runs from the touch, not from the next display update.
    holdStart_ = touch->timestamp();
    if (menuTrigger_ == MenuTrigger::TouchDown) {
        // The touch-down recognizer's activation delay is a UIDelayedAction its touchesBegan:withEvent:
        // starts, so a timer. A recognizer receives the touch when it begins, while the button's
        // touchesBegan can be delayed (an ancestor's delaysTouchesBegan): the timer covers what is left of
        // the delay since the touch began, and fires at the next update when nothing is left. Departure:
        // the menu cannot present before the button's delayed touchesBegan arrives.
        cancelActivationDelay();
        if (const auto dispatcher = EventDispatcher::eventDispatcherForView(*this)) {
            const std::weak_ptr<ItemButton> weak = std::static_pointer_cast<ItemButton>(shared_from_this());
            const double remaining =
                std::max(0.0, activationDelay() - (dispatcher->currentTime() - touch->timestamp()));
            activationDelay_ = Timer::create(remaining, false, [weak](Timer &) {
                if (const auto button = weak.lock()) {
                    button->activationDelay_.reset();
                    button->activationDelayHandler();
                }
            });
            dispatcher->addTimer(activationDelay_);
        }
    } else {
        // The long press's click down and timeout follow the touch duration its recognizer reports on each
        // display link update, so they are measured on display updates.
        setNeedsAnimationUpdate();
    }
    return true;
}

void ItemButton::cancelActivationDelay() {
    if (activationDelay_) {
        const auto timer = std::move(activationDelay_);
        timer->invalidate();
    }
}

void ItemButton::activationDelayHandler() {
    if (!holding_) {
        return;
    }
    holding_ = false;
    if (!isTracking()) {
        return;
    }
    touchDownPossible_ = false;
    if (touchDownIsValid(touch_)) {
        presentMenu();
    }
}

bool ItemButton::continueTracking(const std::shared_ptr<Touch> &touch, const Event &event) {
    if (holding_) {
        if (menuTrigger_ == MenuTrigger::TouchDown && !touchDownIsValid(touch)) {
            holding_ = false;
            cancelActivationDelay();
        } else if (menuTrigger_ == MenuTrigger::LongPress && !longPressIsValid(touch)) {
            // Moving more than 10 points on either axis fails the click driver's recognizer; the touch
            // goes on as a tap.
            holding_ = false;
            clickedDown_ = false;
        }
    }
    return Button::continueTracking(touch, event);
}

void ItemButton::endTracking(const std::shared_ptr<Touch> &touch, const Event &event) {
    holding_ = false;
    cancelActivationDelay();
    if (clickedDown_) {
        // A lift after the click down and before the timeout presents the menu and leaves it open.
        clickedDown_ = false;
        presentMenu();
    } else if (touchDownPossible_) {
        touchDownPossible_ = false;
        if (touchDownIsValid(touch)) {
            presentMenu();
        }
    }
    touch_.reset();
    setOwnsTouch(false);
    Button::endTracking(touch, event);
}

void ItemButton::cancelTracking(const Event *event) {
    holding_ = false;
    cancelActivationDelay();
    clickedDown_ = false;
    touchDownPossible_ = false;
    touch_.reset();
    setOwnsTouch(false);
    Button::cancelTracking(event);
}

void ItemButton::sendActionsForEvents(ControlEvent events, const Event *event) {
    if (presentedByTouch_) {
        const auto suppressed = static_cast<uint32_t>(ControlEvent::TouchUpInside) |
                                static_cast<uint32_t>(ControlEvent::PrimaryActionTriggered);
        events = static_cast<ControlEvent>(static_cast<uint32_t>(events) & ~suppressed);
        if (static_cast<uint32_t>(events) == 0) {
            return;
        }
    }
    Button::sendActionsForEvents(events, event);
}

bool ItemButton::advanceAnimations(double timestamp) {
    const bool pending = Button::advanceAnimations(timestamp);
    if (!holding_ || menuTrigger_ != MenuTrigger::LongPress) {
        return pending;
    }
    if (holdStart_ < 0) {
        holdStart_ = timestamp;
    }
    const double elapsed = timestamp - holdStart_;
    if (elapsed >= clickDownDuration) {
        clickedDown_ = isTracking();
        if (clickedDown_) {
            setOwnsTouch(true);
        }
    }
    if (elapsed < longPressDuration) {
        return true;
    }
    holding_ = false;
    if (!isTracking()) {
        clickedDown_ = false;
        return pending;
    }
    // The click timeout presents the menu under the held touch.
    presentMenu();
    return pending;
}

} // namespace uiui::detail::navigationBar
