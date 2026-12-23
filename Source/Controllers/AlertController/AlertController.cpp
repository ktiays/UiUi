//
//  Created by ktiays on 2026/11/11.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Controllers/AlertController/AlertController.h"
#include "Source/Application/Internal/GlobalState.h"
#include "Source/Glass/GlassGroupView/GlassGroupView.h"
#include "Source/Glass/GlassMaterialProvider/GlassMaterialProvider.h"
#include "UiUi/Animation/Spring.h"
#include "UiUi/Animation/ViewAnimation/ViewAnimation.h"
#include "UiUi/Colors/Color.h"
#include "UiUi/Controllers/Presentation/PresentationController.h"
#include "UiUi/Controllers/Transition/AnimatedTransitioning.h"
#include "UiUi/Controllers/Transition/TransitionContext.h"
#include "UiUi/Controllers/Transition/TransitioningDelegate.h"
#include "UiUi/Gestures/LongPressGestureRecognizer/LongPressGestureRecognizer.h"
#include "UiUi/Interactions/FlexInteraction/FlexInteraction.h"
#include "UiUi/Views/Label/Label.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace uiui {
namespace detail::alert {
namespace {
constexpr double alertWidth = 320;
constexpr double contentInsetTop = 8;
constexpr double contentInsetSide = 24;
constexpr double labelHorizontalInset = 30;
constexpr double cornerRadius = 34;
constexpr double actionHeight = 48;
constexpr double sequenceInset = 16;
constexpr double actionSpacing = 8;
constexpr double actionContentMargin = 12;
constexpr double transitionDuration = 0.404;

double springFraction(double progress) {
    static const Spring spring = Spring::fromSettlingDuration(transitionDuration, 1.0);
    const double clamped = std::clamp(progress, 0.0, 1.0);
    return clamped >= 1.0 ? 1.0 : spring.value(1.0, 0.0, transitionDuration * clamped);
}
} // namespace

// A capsule filled with tertiarySystemFill (or the tint color for the preferred action) whose fill
// fades to 0.4 while highlighted.
class AlertActionView final : public View {
    public:
    explicit AlertActionView(std::shared_ptr<AlertAction> action, bool preferred)
        : action_(std::move(action)), preferred_(preferred) {
        setUserInteractionEnabled(false);
        fill_ = std::make_shared<View>();
        fill_->layer()->setName("AlertActionBackground");
        label_ = std::make_shared<Label>();
        label_->setTextAlignment(TextAlignment::Center);
        label_->setLineBreakMode(LineBreakMode::TruncatingMiddle);
        label_->setAdjustsFontSizeToFitWidth(true);
        label_->setMinimumScaleFactor(0.58);
        label_->setText(action_->title());
    }

    // Subviews are added once the view is owned by a shared pointer.
    void install() {
        addSubview(fill_);
        addSubview(label_);
        updateStyle();
    }

    const std::shared_ptr<AlertAction> &action() const {
        return action_;
    }

    // The width the title needs with the content margins.
    double fittingWidth() const {
        return std::ceil(label_->sizeThatFits({1e9, 1e9}).width) + 2 * actionContentMargin;
    }

    void setHighlighted(bool highlighted) {
        if (highlighted == highlighted_) {
            return;
        }
        highlighted_ = highlighted;
        const auto fill = fill_;
        const double alpha = highlighted ? 0.4 : 1;
        View::animate(0.1, 0, AnimationOptions(), [fill, alpha] { fill->setAlpha(alpha); });
    }

    bool isHighlighted() const {
        return highlighted_;
    }

    void updateStyle() {
        const auto &traits = traitCollection();
        // Regular actions use medium Body; the preferred action uses semibold Body.
        label_->setFont(
            Font::preferredFont(FontTextStyle::Body, traits)
                .withWeight(preferred_ ? FontWeight::Semibold : FontWeight::Medium)
        );
        // Resolve title color and pill background from enabled, destructive, and preferred state.
        const bool destructive = action_->style() == AlertAction::Style::Destructive;
        if (!action_->isEnabled()) {
            label_->setTextColor(Color::tertiaryLabel());
        } else if (destructive) {
            label_->setTextColor(Color::systemRed());
        } else {
            label_->setTextColor(preferred_ ? Color::white() : Color::label());
        }
        fill_->setBackgroundColor(
            preferred_ && action_->isEnabled() && !destructive ? tintColor() : Color::tertiarySystemFill()
        );
    }

    protected:
    void layoutSubviews() override {
        const auto bounds = this->bounds();
        fill_->setFrame(bounds);
        fill_->layer()->setCornerRadius(bounds.size.height / 2);
        label_->setFrame({
            actionContentMargin,
            actionContentMargin,
            std::max(0.0, bounds.size.width - 2 * actionContentMargin),
            std::max(0.0, bounds.size.height - 2 * actionContentMargin),
        });
    }

    void tintColorDidChange() override {
        View::tintColorDidChange();
        updateStyle();
    }

    void traitCollectionDidChange(const TraitCollection &previous) override {
        View::traitCollectionDidChange(previous);
        updateStyle();
    }

    private:
    std::shared_ptr<AlertAction> action_;
    bool preferred_;
    bool highlighted_ = false;
    std::shared_ptr<View> fill_;
    std::shared_ptr<Label> label_;
};

// The glass card with the header and the action buttons.
class AlertView final : public View {
    public:
    explicit AlertView(std::weak_ptr<AlertController> controller) : controller_(std::move(controller)) {
        layer()->setName("AlertView");
        // Regular glass behind the card with a 34 pt continuous corner radius, mirrored on the
        // card's own layer so the flex glow follows the same corners.
        layer()->setCornerRadius(cornerRadius);
        layer()->setCornerCurve(ipr::CornerCurve::Continuous);
        glass_ = std::make_shared<glass::GlassGroupView>();
        glass_->layer()->setName("AlertGlassGroup");
        glass_->setUserInteractionEnabled(false);
        shape_ = std::make_shared<View>();
        shape_->setUserInteractionEnabled(false);
        shape_->layer()->setCornerRadius(cornerRadius);
        shape_->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
        title_ = std::make_shared<Label>();
        message_ = std::make_shared<Label>();
        for (const auto &label : {title_, message_}) {
            label->setNumberOfLines(0);
            label->setUserInteractionEnabled(false);
        }
        // Action views live in their own group view below the header, sized to the action sequence
        // with its insets.
        actionGroup_ = std::make_shared<View>();
        actionGroup_->layer()->setName("AlertActionGroup");
        selection_ = std::make_shared<LongPressGestureRecognizer>();
        selection_->setMinimumPressDuration(0);
        selection_->setAllowableMovement(std::numeric_limits<double>::max());
        selection_->setCancelsTouchesInView(false);
        flex_ = std::make_shared<FlexInteraction>();
        flex_->setPreferredVariant(FlexVariant::Automatic);
        flex_->setPreferredActivationMode(FlexActivationMode::Automatic);
        flex_->setPreferredFlexSources(FlexSources::All);
    }

    void install() {
        addSubview(glass_);
        addSubview(shape_);
        glass_->addTrackedElement(shape_);
        addSubview(title_);
        addSubview(message_);
        addSubview(actionGroup_);
        selection_->addTarget(
            std::static_pointer_cast<AlertView>(shared_from_this()),
            &AlertView::handleActionSelectionGestureRecognizer
        );
        actionGroup_->addGestureRecognizer(selection_);
        addInteraction(flex_);
        // Resolves the glass again in the next layout.
        glassTintSubscription_ = GlobalState::shared().observeGlassTintAmount([this] {
            glassSize_ = {};
            setNeedsLayout();
        });
    }

    void reload() {
        const auto controller = controller_.lock();
        if (!controller) {
            return;
        }
        for (const auto &view : actionViews_) {
            view->removeFromSuperview();
        }
        actionViews_.clear();
        for (const auto &action : controller->actions()) {
            auto view = std::make_shared<AlertActionView>(action, action == controller->preferredAction());
            actionGroup_->addSubview(view);
            view->install();
            actionViews_.push_back(view);
        }
        const bool hasTitle = !controller->title().empty();
        const bool hasMessage = !controller->message().empty();
        const auto &traits = traitCollection();
        // Title uses Headline (or Body when there is no message); message uses Subheadline in
        // secondaryLabel (or Body in label when there is no title).
        title_->setFont(
            Font::preferredFont(hasMessage ? FontTextStyle::Headline : FontTextStyle::Body, traits)
        );
        title_->setTextColor(Color::label());
        title_->setText(controller->title());
        title_->setHidden(!hasTitle);
        message_->setFont(
            Font::preferredFont(hasTitle ? FontTextStyle::Subheadline : FontTextStyle::Body, traits)
        );
        message_->setTextColor(hasTitle ? Color::secondaryLabel() : Color::label());
        message_->setText(controller->message());
        message_->setHidden(!hasMessage);
        setNeedsLayout();
    }

    // The ordered actions: the cancel action first in a row, last in a stack.
    static std::vector<std::shared_ptr<AlertAction>>
    orderedActions(const AlertController &controller, bool horizontal) {
        std::vector<std::shared_ptr<AlertAction>> actions;
        std::shared_ptr<AlertAction> cancel;
        for (const auto &action : controller.actions()) {
            if (action->style() == AlertAction::Style::Cancel) {
                cancel = action;
            } else {
                actions.push_back(action);
            }
        }
        if (cancel) {
            if (horizontal) {
                actions.insert(actions.begin(), cancel);
            } else {
                actions.push_back(cancel);
            }
        }
        return actions;
    }

    ipr::Size sizeThatFits(ipr::Size) const override {
        return {alertWidth, const_cast<AlertView *>(this)->measure(false)};
    }

    protected:
    void layoutSubviews() override {
        measure(true);
    }

    void traitCollectionDidChange(const TraitCollection &previous) override {
        View::traitCollectionDidChange(previous);
        if (previous.preferredContentSizeCategory != traitCollection().preferredContentSizeCategory ||
            previous.hasDifferentColorAppearance(traitCollection())) {
            reload();
            glassSize_ = {};
        }
    }

    private:
    // Lays the header and the actions out (or only measures), returning the card's height.
    double measure(bool apply) {
        const auto controller = controller_.lock();
        if (!controller) {
            return 0;
        }
        const double width = alertWidth;
        const double labelWidth = width - 2 * labelHorizontalInset;
        const bool hasTitle = !controller->title().empty();
        const bool hasMessage = !controller->message().empty();
        const bool hasActions = !actionViews_.empty();
        // Baseline-based header: top to the first baseline is 18 + lineHeight (30 with no message and
        // no actions); between labels is message lineHeight + 8; last baseline to header bottom is 8
        // with actions, else 30.
        std::vector<std::shared_ptr<Label>> labels;
        if (hasTitle) {
            labels.push_back(title_);
        }
        if (hasMessage) {
            labels.push_back(message_);
        }
        // A label's baselines come from its text laid out in its bounds, so each label takes its size at the
        // label width before they are read: measured with its previous bounds (none before the first layout),
        // a message that wraps counted as one line, and the card grew by a line in the next layout.
        std::vector<ipr::Size> sizes;
        for (const auto &label : labels) {
            const auto fitted = label->sizeThatFits({labelWidth, 1e9});
            const ipr::Size size{labelWidth, std::ceil(fitted.height)};
            if (const auto current = label->bounds().size; current != size) {
                const auto center = label->center();
                label->setFrame(
                    {center.x - current.width / 2, center.y - current.height / 2, size.width, size.height}
                );
            }
            sizes.push_back(size);
        }
        double header = 0;
        double baseline = 0;
        std::vector<std::pair<std::shared_ptr<Label>, double>> placed;
        for (size_t i = 0; i < labels.size(); ++i) {
            const auto &label = labels[i];
            const double lineHeight = label->font().lineHeight();
            if (i == 0) {
                baseline = (labels.size() == 1 && !hasActions ? 30 : 18) + lineHeight;
            } else {
                baseline += lineHeight + 8;
            }
            const double top = baseline - label->firstBaselineOffsetFromTop();
            placed.push_back({label, top});
            baseline = top + label->lastBaselineOffsetFromTop();
        }
        if (!labels.empty()) {
            header = baseline + (hasActions ? 8 : labelHorizontalInset);
        }
        // Center header text when every visible label fits on one line; use natural leading
        // alignment when any label wraps onto multiple lines.
        bool multiline = false;
        for (size_t i = 0; i < labels.size(); ++i) {
            const double lines = std::round(sizes[i].height / labels[i]->font().lineHeight());
            multiline = multiline || lines > 1;
        }
        if (apply) {
            for (size_t i = 0; i < placed.size(); ++i) {
                const auto &[label, top] = placed[i];
                label->setFrame({labelHorizontalInset, top, labelWidth, sizes[i].height});
                label->setTextAlignment(multiline ? TextAlignment::Natural : TextAlignment::Center);
            }
        }
        // Arrange actions horizontally for fewer than three actions when every title fits the item width.
        const size_t count = actionViews_.size();
        const double itemWidth =
            count > 0 ? (width - 2 * sequenceInset - (static_cast<double>(count) - 1) * actionSpacing) / count
                      : 0;
        bool horizontal = count > 0 && count < 3;
        for (const auto &view : actionViews_) {
            horizontal = horizontal && view->fittingWidth() <= itemWidth;
        }
        double height = header;
        if (count > 0) {
            const auto order = orderedActions(*controller, horizontal);
            // Action frames are in the group view, whose top is the header's bottom.
            const double y = sequenceInset;
            for (size_t index = 0; index < order.size(); ++index) {
                const auto view = viewFor(order[index]);
                if (!view) {
                    continue;
                }
                ipr::Rect frame =
                    horizontal
                        ? ipr::
                              Rect{sequenceInset + index * (itemWidth + actionSpacing), y, itemWidth, actionHeight}
                        : ipr::Rect{
                              sequenceInset,
                              y + index * (actionHeight + actionSpacing),
                              width - 2 * sequenceInset,
                              actionHeight
                          };
                if (apply) {
                    view->setFrame(frame);
                }
            }
            const double rows = horizontal ? 1 : static_cast<double>(count);
            // Size the action group view to the action sequence plus top and bottom insets.
            const double group =
                sequenceInset + rows * actionHeight + (rows - 1) * actionSpacing + sequenceInset;
            if (apply) {
                actionGroup_->setFrame({0, header, width, group});
            }
            height = header + group;
        } else if (apply) {
            actionGroup_->setFrame({0, header, width, 0});
        }
        height = std::max(height, 44.0);
        if (apply) {
            const ipr::Rect bounds{0, 0, width, height};
            shape_->setFrame(bounds);
            glass_->setFrame(bounds);
            if (glassSize_ != bounds.size) {
                glassSize_ = bounds.size;
                glass_->setResolvedGlass(
                    glass::GlassMaterialProvider::resolve(
                        {glass::GlassVariant::Regular,
                         bounds.size,
                         traitCollection().userInterfaceStyle,
                         std::nullopt,
                         traitCollection().displayScale > 0 ? traitCollection().displayScale : 3}
                    )
                );
            }
        }
        return height;
    }

    std::shared_ptr<AlertActionView> viewFor(const std::shared_ptr<AlertAction> &action) const {
        for (const auto &view : actionViews_) {
            if (view->action() == action) {
                return view;
            }
        }
        return nullptr;
    }

    // The first action view containing the recognizer's location in the group view.
    std::shared_ptr<AlertActionView> actionViewAtCurrentLocation(const GestureRecognizer &recognizer) const {
        const auto location = recognizer.locationInView(actionGroup_);
        if (!location) {
            return nullptr;
        }
        const auto point = *location;
        for (const auto &view : actionViews_) {
            const auto center = view->center();
            const auto size = view->bounds().size;
            const ipr::Rect frame{
                center.x - size.width / 2, center.y - size.height / 2, size.width, size.height
            };
            if (point.x >= frame.origin.x && point.x < frame.origin.x + frame.size.width &&
                point.y >= frame.origin.y && point.y < frame.origin.y + frame.size.height) {
                return view;
            }
        }
        return nullptr;
    }

    void handleActionSelectionGestureRecognizer(LongPressGestureRecognizer &recognizer) {
        if (!actionGroup_->window()) {
            return;
        }
        const auto under = actionViewAtCurrentLocation(recognizer);
        const bool enabled = under && under->action()->isEnabled();
        const bool accessibilitySize =
            isAccessibilityCategory(actionGroup_->traitCollection().preferredContentSizeCategory);
        const auto highlight = [&] {
            if (enabled) {
                under->setHighlighted(true);
            }
        };
        const auto unhighlight = [&](bool all) {
            for (const auto &view : actionViews_) {
                if (all || view != under) {
                    view->setHighlighted(false);
                }
            }
        };
        switch (recognizer.state()) {
            case GestureState::Began:
                highlight();
                break;
            case GestureState::Changed: {
                // At accessibility sizes a finger that moves onto an action highlights it only while another
                // action is highlighted.
                bool anyHighlighted = false;
                for (const auto &view : actionViews_) {
                    anyHighlighted = anyHighlighted || view->isHighlighted();
                }
                unhighlight(false);
                if (!accessibilitySize || anyHighlighted) {
                    highlight();
                }
                break;
            }
            case GestureState::Ended: {
                if (!enabled) {
                    unhighlight(true);
                    break;
                }
                const bool highlighted = under->isHighlighted();
                unhighlight(true);
                if (highlighted) {
                    if (const auto controller = controller_.lock()) {
                        controller->dismissAnimated(true, under->action());
                    }
                }
                break;
            }
            case GestureState::Cancelled:
                unhighlight(true);
                break;
            default:
                break;
        }
    }

    std::weak_ptr<AlertController> controller_;
    std::shared_ptr<glass::GlassGroupView> glass_;
    std::shared_ptr<View> shape_;
    std::shared_ptr<Label> title_;
    std::shared_ptr<Label> message_;
    std::shared_ptr<View> actionGroup_;
    std::vector<std::shared_ptr<AlertActionView>> actionViews_;
    std::shared_ptr<LongPressGestureRecognizer> selection_;
    std::shared_ptr<FlexInteraction> flex_;
    ipr::Size glassSize_;
    Subscription glassTintSubscription_;
};

// The alert centered on the container's safe area within the content insets, over a dimming view of
// black at 0.2 (0.48 in dark style). A tap outside does not dismiss an alert.
class AlertPresentationController final : public PresentationController {
    public:
    using PresentationController::PresentationController;

    std::shared_ptr<View> dimmingView() const {
        return dimming_;
    }

    ipr::Rect frameOfPresentedViewInContainerView() const override {
        const auto container = containerView();
        const auto presented = presentedViewController();
        if (!container || !presented) {
            return {};
        }
        const auto bounds = container->bounds();
        const auto safe = container->safeAreaInsets();
        // Top and bottom margins are 8 pt (24 pt horizontally), expanded to at least the safe area.
        const double top = std::max(contentInsetTop, safe.top);
        const double bottom = std::max(contentInsetTop, safe.bottom);
        const double height =
            std::min(presented->view()->sizeThatFits(bounds.size).height, bounds.size.height - top - bottom);
        const double centerX = bounds.origin.x + safe.left + (bounds.size.width - safe.left - safe.right) / 2;
        double centerY = bounds.origin.y + safe.top + (bounds.size.height - safe.top - safe.bottom) / 2;
        centerY = std::clamp(
            centerY,
            bounds.origin.y + top + height / 2,
            bounds.origin.y + bounds.size.height - bottom - height / 2
        );
        return {centerX - alertWidth / 2, centerY - height / 2, alertWidth, height};
    }

    bool shouldRemovePresentersView() const override {
        return false;
    }

    void presentationTransitionWillBegin() override {
        const auto container = containerView();
        if (!dimming_) {
            dimming_ = std::make_shared<View>();
            dimming_->layer()->setName("AlertDimmingView");
        }
        container->insertSubview(dimming_, 0);
        layoutDimming();
        dimming_->setAlpha(0);
    }

    void dismissalTransitionDidEnd(bool completed) override {
        if (completed && dimming_) {
            dimming_->removeFromSuperview();
        }
    }

    void containerViewWillLayoutSubviews() override {
        layoutDimming();
        if (const auto presented = presentedViewController(); presented && presented->isViewLoaded()) {
            const auto view = presented->view();
            if (view->superview() == containerView()) {
                const auto frame = frameOfPresentedViewInContainerView();
                const auto transform = view->transform();
                View::performWithoutAnimation([&] {
                    view->setTransform({});
                    view->setFrame(frame);
                    view->setTransform(transform);
                });
            }
        }
    }

    private:
    void layoutDimming() {
        const auto container = containerView();
        if (!container || !dimming_) {
            return;
        }
        const bool dark = container->traitCollection().userInterfaceStyle == UserInterfaceStyle::Dark;
        View::performWithoutAnimation([&] {
            dimming_->setFrame(container->bounds());
            dimming_->setBackgroundColor(Color(0, 0, 0, dark ? 0.48 : 0.2));
        });
    }

    std::shared_ptr<View> dimming_;
};

class AlertTransitionAnimator final : public AnimatedTransitioning {
    public:
    explicit AlertTransitionAnimator(bool presenting) : presenting_(presenting) {}

    double transitionDuration(const TransitionContext &) const override {
        return detail::alert::transitionDuration;
    }

    void animateTransition(const std::shared_ptr<TransitionContext> &context) override {
        const auto key = presenting_ ? TransitionKey::To : TransitionKey::From;
        const auto view = context->viewForKey(key);
        const auto controller = context->viewControllerForKey(key);
        const auto presentation =
            controller
                ? std::dynamic_pointer_cast<AlertPresentationController>(controller->presentationController())
                : nullptr;
        const auto dimming = presentation ? presentation->dimmingView() : nullptr;
        const bool presenting = presenting_;
        context->animate(detail::alert::transitionDuration, [view, dimming, presenting](double progress) {
            const double fraction = springFraction(progress);
            const double alpha = presenting ? fraction : 1 - fraction;
            View::performWithoutAnimation([&] {
                if (view) {
                    view->setAlpha(alpha);
                    // Reduce Motion keeps the scale at 1 (not observed by UiUi yet).
                    const double scale = presenting ? 1.2 + (1 - 1.2) * fraction : 1;
                    view->setTransform(ipr::Transform3D::scale(scale, scale));
                }
                if (dimming) {
                    dimming->setAlpha(alpha);
                }
            });
        });
    }

    private:
    bool presenting_;
};

class AlertTransitioningDelegate final : public TransitioningDelegate {
    public:
    std::shared_ptr<AnimatedTransitioning> animationControllerForPresentedController(
        const std::shared_ptr<ViewController> &,
        const std::shared_ptr<ViewController> &,
        const std::shared_ptr<ViewController> &
    ) override {
        return std::make_shared<AlertTransitionAnimator>(true);
    }

    std::shared_ptr<AnimatedTransitioning>
    animationControllerForDismissedController(const std::shared_ptr<ViewController> &) override {
        return std::make_shared<AlertTransitionAnimator>(false);
    }

    std::shared_ptr<PresentationController> presentationControllerForPresentedController(
        const std::shared_ptr<ViewController> &presented,
        const std::shared_ptr<ViewController> &presenting,
        const std::shared_ptr<ViewController> &
    ) override {
        return std::make_shared<AlertPresentationController>(
            presented, presenting, PresentationStyle::Custom
        );
    }
};
} // namespace detail::alert

std::shared_ptr<AlertAction> AlertAction::create(std::string title, Style style, Handler handler) {
    return std::shared_ptr<AlertAction>(new AlertAction(std::move(title), style, std::move(handler)));
}

void AlertAction::setEnabled(bool enabled) {
    enabled_ = enabled;
    if (const auto controller = controller_.lock()) {
        controller->contentChanged();
    }
}

std::shared_ptr<AlertController>
AlertController::create(std::string title, std::string message, Style style) {
    return std::shared_ptr<AlertController>(new AlertController(std::move(title), std::move(message), style));
}

AlertController::AlertController(std::string title, std::string message, Style style)
    : message_(std::move(message)), style_(style),
      transitioningDelegate_(std::make_shared<detail::alert::AlertTransitioningDelegate>()) {
    if (style == Style::ActionSheet) {
        throw std::invalid_argument("The action sheet style is not built yet");
    }
    setTitle(std::move(title));
    // Present the alert using its built-in custom transitioning delegate.
    setModalPresentationStyle(PresentationStyle::Custom);
    setTransitioningDelegate(transitioningDelegate_);
}

AlertController::~AlertController() = default;

void AlertController::setMessage(std::string message) {
    message_ = std::move(message);
    contentChanged();
}

void AlertController::addAction(const std::shared_ptr<AlertAction> &action) {
    if (!action) {
        throw std::invalid_argument("An alert action must not be null");
    }
    if (action->style() == AlertAction::Style::Cancel) {
        for (const auto &existing : actions_) {
            if (existing->style() == AlertAction::Style::Cancel) {
                throw std::invalid_argument("An alert has at most one cancel action");
            }
        }
    }
    action->controller_ = std::static_pointer_cast<AlertController>(shared_from_this());
    actions_.push_back(action);
    contentChanged();
}

void AlertController::setPreferredAction(const std::shared_ptr<AlertAction> &action) {
    if (action && std::find(actions_.begin(), actions_.end(), action) == actions_.end()) {
        throw std::invalid_argument("The preferred action must be one of the alert's actions");
    }
    preferredAction_ = action;
    contentChanged();
}

void AlertController::loadView() {
    alertView_ = std::make_shared<detail::alert::AlertView>(
        std::static_pointer_cast<AlertController>(shared_from_this())
    );
    alertView_->install();
    alertView_->reload();
    setView(alertView_);
}

void AlertController::contentChanged() {
    if (alertView_) {
        alertView_->reload();
        if (const auto superview = alertView_->superview()) {
            superview->setNeedsLayout();
        }
    }
}

void AlertController::dismissAnimated(bool animated, const std::shared_ptr<AlertAction> &triggeringAction) {
    // Run the triggering action's handler once, after the dismissal animation completes.
    const auto &action = triggeringAction;
    if (dismissing_) {
        return;
    }
    dismissing_ = true;
    const auto presenting = presentingViewController();
    const auto self = std::static_pointer_cast<AlertController>(shared_from_this());
    const auto run = [self, action](bool) {
        self->dismissing_ = false;
        if (action && action->handler_) {
            action->handler_(*action);
        }
    };
    if (presenting) {
        presenting->dismiss(animated, run);
    } else {
        run(true);
    }
}
} // namespace uiui
