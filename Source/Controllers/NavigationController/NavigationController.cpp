//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Controllers/NavigationController/NavigationController.h"
#include "Source/Controllers/NavigationController/Internal/LargeTitleView.h"
#include "UiUi/Views/ScrollView/ScrollView.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Controllers/Transition/TransitionCoordinator.h"
#include "Source/Controllers/NavigationController/Internal/NavigationInteractionController.h"
#include "Source/Controllers/NavigationController/Internal/NavigationTransitionAnimator.h"
#include "Source/Views/NavigationBar/Internal/LargeTitlePresentation.h"
#include "Source/Controllers/Transition/Internal/TransitionView.h"
#include <algorithm>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <unordered_set>

namespace uiui {
namespace {
// The bar's height without a large title: its 54-point content row, the minimum of the intrinsic height
// range.
constexpr double barRowHeight = 54;
} // namespace

std::shared_ptr<ViewController> NavigationController::topViewController() const {
    return stack_.empty() ? nullptr : stack_.back();
}

std::shared_ptr<ViewController> NavigationController::visibleViewController() const {
    if (auto presented = presentedViewController()) {
        if (auto navigation = std::dynamic_pointer_cast<NavigationController>(presented)) {
            return navigation->visibleViewController();
        }
        return presented;
    }
    return topViewController();
}

std::shared_ptr<ViewController> NavigationController::childForHomeIndicatorAutoHidden() const {
    return topViewController();
}

std::shared_ptr<NavigationBar> NavigationController::navigationBar() {
    if (!navigationBar_) {
        navigationBar_ = std::make_shared<NavigationBar>();
        navigationBar_->managed_ = true;
        auto weakSelf = std::weak_ptr(std::static_pointer_cast<NavigationController>(shared_from_this()));
        navigationBar_->backAction_ = [weakSelf] {
            if (auto self = weakSelf.lock(); self && !self->changing_ && !self->isTransitioning()) {
                self->popViewController();
            }
        };
        // _navigationBar:requestPopToItem: and _tryRequestPopToItem:: the back menu pops to the controller
        // that owns the item, animated.
        navigationBar_->popToItemAction_ = [weakSelf](const std::shared_ptr<NavigationItem> &item) {
            const auto self = weakSelf.lock();
            if (!self || self->changing_ || self->isTransitioning()) {
                return;
            }
            for (const auto &controller : self->stack_) {
                if (controller->navigationItem() == item) {
                    self->popToViewController(controller, true);
                    return;
                }
            }
        };
        updateNavigationItems(false);
    }
    return navigationBar_;
}

void NavigationController::updateNavigationItems(bool transitioning) {
    if (!navigationBar_) {
        return;
    }
    std::vector<std::shared_ptr<NavigationItem>> items;
    for (const auto &controller : stack_) {
        items.push_back(controller->navigationItem());
    }

    navigationBar_->setManagedItems(std::move(items), transitioning);
}

void NavigationController::viewDidLoad() {
    ViewController::viewDidLoad();

    view()->setClipsToBounds(true);

    auto content = std::make_shared<TransitionView>();

    const auto weakSelf = std::weak_ptr(std::static_pointer_cast<NavigationController>(shared_from_this()));

    content->childFrame_ = [weakSelf](const auto &controller) {
        auto self = weakSelf.lock();
        return self ? self->frameForChild(controller) : ipr::Rect{};
    };
    contentView_ = content;
    contentView_->setClipsToBounds(true);

    view()->addSubview(contentView_);

    view()->addSubview(navigationBar());

    if (auto top = topViewController()) {
        contentView_->addSubview(top->view());
    }
    if (!interaction_) {
        interaction_ = std::make_shared<NavigationInteractionController>(
            std::static_pointer_cast<NavigationController>(shared_from_this())
        );
    }
    interaction_->attach(view());
    shouldReverseLayoutDirection_ =
        view()->effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
    interaction_->setShouldReverseLayoutDirection(shouldReverseLayoutDirection_);

    viewWillLayoutSubviews();
}

std::shared_ptr<View> NavigationController::transitionContainerView() {
    view();

    return contentView_;
}

std::shared_ptr<ScreenEdgePanGestureRecognizer> NavigationController::interactivePopGestureRecognizer() {
    view();

    return interaction_->gestureRecognizer();
}

std::shared_ptr<PanGestureRecognizer> NavigationController::interactiveContentPopGestureRecognizer() {
    view();
    return interaction_->contentGestureRecognizer();
}

bool NavigationController::canBeginInteractivePop() const {
    if (changing_ || isTransitioning() || presentedViewController() || navigationBarHidden_ ||
        stack_.size() < 2 || appearanceState() != AppearanceState::Appeared) {
        return false;
    }
    // A touch owned by a bar button's menu does not initiate an interactive pop.
    if (navigationBar_ && navigationBar_->barButtonOwnsTouch()) {
        return false;
    }
    const auto item = stack_.back()->navigationItem();

    return !item->hidesBackButton() &&
           (item->leftBarButtonItems().empty() || item->leftItemsSupplementBackButton());
}

void NavigationController::beginInteractivePop() {
    if (!canBeginInteractivePop()) {
        return;
    }
    if (navigationBar_) {
        navigationBar_->cancelPlatterFlexContacts();
    }
    startingInteractivePop_ = true;
    try {
        popViewController(true);
    } catch (...) {
        startingInteractivePop_ = false;
        throw;
    }
    startingInteractivePop_ = false;
}

void NavigationController::setNavigationBarHidden(bool hidden) {
    navigationBarHidden_ = hidden;
    if (isViewLoaded()) {
        view()->setNeedsLayout();
    }
}

std::vector<std::shared_ptr<ViewController>> NavigationController::childrenForAppearanceForwarding() const {
    return {};
}

void NavigationController::viewWillAppear(bool animated) {
    appearanceTop_ = topViewController();

    if (appearanceTop_) {
        appearanceTop_->beginAppearanceTransition(true, animated);
        if (auto delegate = delegate_.lock()) {
            delegate->willShow(*this, appearanceTop_, animated);
        }
    }
}

void NavigationController::viewDidAppear(bool animated) {
    auto appeared = std::move(appearanceTop_);

    if (appeared) {
        appeared->endAppearanceTransition();
        if (auto delegate = delegate_.lock()) {
            delegate->didShow(*this, appeared, animated);
        }
    }
}

void NavigationController::viewWillDisappear(bool animated) {
    appearanceTop_ = topViewController();

    if (appearanceTop_) {
        appearanceTop_->beginAppearanceTransition(false, animated);
    }
}

void NavigationController::viewDidDisappear(bool) {
    auto disappeared = std::move(appearanceTop_);

    if (disappeared) {
        disappeared->endAppearanceTransition();
    }
}

ipr::Rect NavigationController::frameForChild(const std::shared_ptr<ViewController> &controller) {
    // A push or pop switches the bar to the new top's large title state before the child is placed.
    if (controller == topViewController()) {
        updateLargeTitle();
    }
    auto frame = contentView_->bounds();

    const auto inherited = view()->safeAreaInsets();

    const double height =
        inherited.top + (navigationBarHidden_ ? 0 : navigationBar_->sizeThatFits(frame.size).height);
    const bool extendsTop = (static_cast<unsigned>(controller->edgesForExtendedLayout()) & 1) != 0;
    const bool overlays =
        extendsTop && (navigationBar_->isTranslucent() || controller->extendedLayoutIncludesOpaqueBars());
    controller->setContentOverlayInsets(
        {overlays ? height : 0, inherited.left, inherited.bottom, inherited.right}
    );
    if (!overlays) {
        frame.origin.y += height;
        frame.size.height = std::max(0.0, frame.size.height - height);
    }
    if (controller->isViewLoaded()) {
        controller->updateContentScrollViewsForNavigation(navigationBar_->isTranslucent());
    }
    return frame;
}

void NavigationController::viewWillLayoutSubviews() {
    if (!contentView_) {
        return;
    }
    // The interactive and animated transitions reverse with the container view's effective direction (its
    // _shouldReverseLayoutDirection). A change of the view's attribute or layout direction trait lays it
    // out again; a running transition keeps its direction.
    const bool reverse =
        view()->effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
    if (reverse != shouldReverseLayoutDirection_ && !isTransitioning() && !changing_) {
        shouldReverseLayoutDirection_ = reverse;
        interaction_->setShouldReverseLayoutDirection(reverse);
    }
    updateLargeTitle();
    const auto bounds = view()->bounds();

    const double height = navigationBarHidden_ ? 0 : navigationBar_->sizeThatFits(bounds.size).height;
    navigationBar_->setHidden(navigationBarHidden_);

    // The large title stretches the bar past its unfolded height on overscroll; the children's safe
    // area keeps the unfolded height, so the content rubber-bands back to rest.
    const double stretch = std::max(0.0, largeTitleHeight_ - largeTitleRestingHeight_);
    navigationBar_->setFrame(
        {bounds.origin.x, bounds.origin.y + view()->safeAreaInsets().top, bounds.size.width, height + stretch}
    );
    contentView_->setFrame(bounds);
    updateTopEdgeBar();

    if (auto coordinator = transitionCoordinator()) {
        if (auto context = coordinator->context(); context && !context->isCompleted() && changing_) {
            return;
        }
    }
    if (auto top = topViewController()) {
        top->view()->setFrame(frameForChild(top));
    }
    // The large title spans its scroll view, which now has its frame.
    updateLargeTitle();
}

void NavigationController::viewControllerTransitionWillBegin(const TransitionContext &context) {
    if (context.operation() == TransitionOperation::Present ||
        context.operation() == TransitionOperation::Dismiss) {
        return;
    }
    const auto weakBar = std::weak_ptr(navigationBar_);
    if (navigationBar_) {
        navigationBar_->beginButtonTransition(context.initiallyInteractive(), context.isAnimated());
    }
    context.coordinator()->notifyWhenInteractionChanges([weakBar](const auto &current) {
        if (auto bar = weakBar.lock()) {
            bar->endButtonInteraction(current.transitionWasCancelled());
        }
    });
    context.coordinator()->animateAlongsideTransition([weakBar](const auto &current, double progress) {
        if (auto bar = weakBar.lock()) {
            bar->updateButtonInteraction(current.isInteractive());
            bar->setTransitionProgress(progress);
        }
    });
    if (auto delegate = delegate_.lock()) {
        delegate->willShow(*this, context.viewControllerForKey(TransitionKey::To), context.isAnimated());
    }
}

void NavigationController::viewControllerTransitionWillComplete(
    const TransitionContext &context, bool completed
) {
    if (context.operation() != TransitionOperation::Present &&
        context.operation() != TransitionOperation::Dismiss) {
        if (!completed) {
            stack_ = previousStack_;
        }
        if (navigationBar_) {
            navigationBar_->completeTransition(completed);
        }
    }
}

void NavigationController::setViewControllers(
    std::vector<std::shared_ptr<ViewController>> controllers, bool animated, Completion completion
) {
    const auto destination = controllers.empty() ? nullptr : controllers.back();

    const auto operation = std::find(stack_.begin(), stack_.end(), destination) == stack_.end()
                               ? TransitionOperation::Push
                               : TransitionOperation::Pop;
    changeStack(std::move(controllers), animated, operation, std::move(completion), false);
}

void NavigationController::pushViewController(
    const std::shared_ptr<ViewController> &controller, bool animated, Completion completion
) {
    auto controllers = stack_;
    controllers.push_back(controller);

    changeStack(std::move(controllers), animated, TransitionOperation::Push, std::move(completion));
}

std::shared_ptr<ViewController>
NavigationController::popViewController(bool animated, Completion completion) {
    if (stack_.size() < 2) {
        if (completion) {
            completion(true);
        }
        return nullptr;
    }
    auto removed = stack_.back();

    auto controllers = stack_;
    controllers.pop_back();

    changeStack(std::move(controllers), animated, TransitionOperation::Pop, std::move(completion));

    return removed;
}

std::vector<std::shared_ptr<ViewController>> NavigationController::popToViewController(
    const std::shared_ptr<ViewController> &controller, bool animated, Completion completion
) {
    const auto position = std::find(stack_.begin(), stack_.end(), controller);

    if (position == stack_.end()) {
        if (completion) {
            completion(false);
        }
        return {};
    }
    if (controller == topViewController()) {
        if (completion) {
            completion(true);
        }
        return {};
    }
    std::vector<std::shared_ptr<ViewController>> removed(position + 1, stack_.end());

    std::vector<std::shared_ptr<ViewController>> retained(stack_.begin(), position + 1);

    changeStack(std::move(retained), animated, TransitionOperation::Pop, std::move(completion));

    return removed;
}

std::vector<std::shared_ptr<ViewController>>
NavigationController::popToRootViewController(bool animated, Completion completion) {
    if (stack_.empty()) {
        if (completion) {
            completion(true);
        }
        return {};
    }
    return popToViewController(stack_.front(), animated, std::move(completion));
}

void NavigationController::changeStack(
    std::vector<std::shared_ptr<ViewController>> controllers,
    bool animated,
    TransitionOperation operation,
    Completion completion,
    bool loadsView
) {
    if (changing_ || isTransitioning()) {
        throw std::logic_error("Navigation is busy");
    }
    std::unordered_set<ViewController *> unique;
    for (const auto &controller : controllers) {
        if (!controller || controller.get() == this || !unique.insert(controller.get()).second ||
            (controller->parentViewController() && controller->parentViewController().get() != this) ||
            controller->presentingViewController() || controller->presentedViewController() ||
            controller->isTransitioning() || (!controller->parentViewController() && controller->window())) {
            throw std::invalid_argument("Navigation stack must contain unique unowned controllers");
        }
        for (auto ancestor = parentViewController(); ancestor; ancestor = ancestor->parentViewController()) {
            if (ancestor == controller) {
                throw std::invalid_argument("Navigation cannot contain its ancestor");
            }
        }
    }
    if (controllers == stack_) {
        if (completion) {
            completion(true);
        }
        return;
    }
    animated =
        animated && window() && !window()->isHidden() && appearanceState() == AppearanceState::Appeared;
    auto oldStack = stack_;
    previousStack_ = oldStack;
    auto from = topViewController();

    auto to = controllers.empty() ? nullptr : controllers.back();

    if (to && from != to && to->isViewLoaded() && to->view()->superview()) {
        throw std::invalid_argument("Navigation destination view must be detached");
    }
    if (loadsView) {
        view();
    }
    const bool updatesView = isViewLoaded();

    const bool changesVisibleController = updatesView && from != to;
    changing_ = true;
    for (const auto &controller : controllers) {
        if (!controller->parentViewController()) {
            addChild(controller);
        }
    }
    for (const auto &controller : oldStack) {
        if (std::find(controllers.begin(), controllers.end(), controller) == controllers.end()) {
            controller->willMoveToParent(nullptr);
        }
    }
    stack_ = controllers;
    updateNavigationItems(animated && from && to && from != to);

    auto weakSelf = std::weak_ptr<NavigationController>(
        std::static_pointer_cast<NavigationController>(shared_from_this())
    );
    auto finish = [weakSelf,
                   oldStack,
                   controllers,
                   animated,
                   changesVisibleController,
                   completion = std::move(completion)](bool success) {
        auto self = weakSelf.lock();
        if (!self) {
            return;
        }
        self->stack_ = success ? controllers : oldStack;
        const auto discarded = success ? oldStack : controllers;
        for (const auto &controller : discarded) {
            if (std::find(self->stack_.begin(), self->stack_.end(), controller) == self->stack_.end()) {
                if (!success) {
                    controller->willMoveToParent(nullptr);
                }
                controller->removeFromParent();
            }
        }
        for (const auto &controller : self->stack_) {
            const auto &previous = success ? oldStack : controllers;
            if (std::find(previous.begin(), previous.end(), controller) == previous.end()) {
                if (!success) {
                    controller->willMoveToParent(self);
                }
                controller->didMoveToParent(self);
            }
        }
        if (self->navigationBar_) {
            self->navigationBar_->completeTransition(success);
            self->updateNavigationItems(false);
        }
        self->previousStack_.clear();
        self->changing_ = false;
        if (self->isViewLoaded()) {
            self->view()->setNeedsLayout();
        }
        if (changesVisibleController && self->topViewController()) {
            if (auto delegate = self->delegate_.lock()) {
                delegate->didShow(*self, self->topViewController(), animated);
            }
        }
        self->setNeedsUpdateOfHomeIndicatorAutoHidden();
        if (completion) {
            completion(success);
        }
    };
    try {
        auto delegate = delegate_.lock();
        if (!updatesView || !from || !to || from == to) {
            if (delegate && changesVisibleController && to) {
                delegate->willShow(*this, to, animated);
            }
            if (updatesView && !from && to) {
                contentView_->addSubview(to->view());
                to->view()->setFrame(frameForChild(to));
                if (appearanceState() == AppearanceState::Appeared) {
                    to->beginAppearanceTransition(true, false);
                    to->endAppearanceTransition();
                }
            }
            if (updatesView && from && !to) {
                const bool appeared = from->appearanceState() == AppearanceState::Appeared;
                if (appeared) {
                    from->beginAppearanceTransition(false, false);
                }
                from->view()->removeFromSuperview();
                if (appeared) {
                    from->endAppearanceTransition();
                }
            }
            finish(true);
            return;
        }
        auto animator = animated && delegate && !startingInteractivePop_
                            ? delegate->animationController(*this, operation, from, to)
                            : nullptr;
        auto interactor = delegate && animator ? delegate->interactionController(*this, animator) : nullptr;
        if (!animator) {
            animator = std::make_shared<NavigationTransitionAnimator>(shouldReverseLayoutDirection_);
        }
        if (startingInteractivePop_) {
            interactor = interaction_;
        }
        transition(from, to, animated, animator, interactor, finish, operation);
    } catch (...) {
        if (changing_) {
            finish(false);
        }
        throw;
    }
}

void NavigationController::updateTopEdgeBar() {
    // The bar reports its 54-point row to the top controller's content scroll view while the row shows
    // items, with floating elements while the inline title shows. A large title bar hides its title
    // elements while it is unfolded, so without buttons it reports nothing then.
    const auto top = topViewController();
    if (!top || !top->isViewLoaded()) {
        return;
    }
    const auto scrollView = top->contentOrObservableScrollView(ScreenEdge::Top);
    if (!scrollView) {
        return;
    }
    if (navigationBarHidden_ || !scrollView->isDescendantOfView(view())) {
        scrollView->setTopEdgeBar(std::nullopt);
        return;
    }
    // The bar in the scroll view's viewport coordinates.
    const auto viewportTop = scrollView->convertPointToView({0, scrollView->bounds().origin.y}, view());
    const auto barTop = navigationBar_->convertPointToView({0, 0}, view());
    if (!viewportTop || !barTop) {
        return;
    }
    const auto item = top->navigationItem();
    // A change of the item can change what the bar reports; it lays the controller's view out again.
    item->observe(view());
    const bool hasTitle = !item->title().empty() || !top->title().empty() || item->titleView();
    const bool hasButtons = !item->leftBarButtonItems().empty() || !item->rightBarButtonItems().empty() ||
                            (stack_.size() > 1 && !item->hidesBackButton());
    const bool showsInlineTitle = hasTitle && largeTitleHeight_ <= 0;
    ScrollView::TopEdgeBar bar;
    bar.statusBarInset = barTop->y - viewportTop->y;
    bar.barHeight = navigationBar_->bounds().size.height;
    bar.barBottom = bar.statusBarInset + std::min(bar.barHeight, 54.0);
    // A large title bar with a button reports its row in every state; a titleless bar with only a
    // button does not.
    bar.reportsRow = showsInlineTitle || (hasButtons && hasTitle);
    bar.hasFloatingElements = showsInlineTitle;
    scrollView->setTopEdgeBar(bar, animatesTopEdgeBar_);
}

// MARK: - Large titles

bool NavigationController::showsLargeTitle(const std::shared_ptr<ViewController> &controller) const {
    if (!navigationBar_) {
        return false;
    }
    const bool largeTitlesApply = navigationBar_->prefersLargeTitles() &&
                                  traitCollection().verticalSizeClass != UserInterfaceSizeClass::Compact;
    std::vector<std::shared_ptr<NavigationItem>> items;
    std::optional<size_t> index;
    for (const auto &entry : stack_) {
        if (entry == controller) {
            index = items.size();
        }
        items.push_back(entry->navigationItem());
    }
    const bool primaryColumn =
        detail::navigationBar::hasSplitViewControllerContextPrimaryColumn(navigationBar_->traitCollection());
    return index &&
           detail::navigationBar::largeTitlePresentation(items, *index, largeTitlesApply, primaryColumn) ==
               detail::navigationBar::LargeTitlePresentation::Large;
}

void NavigationController::setLargeTitleController(const std::shared_ptr<ViewController> &controller) {
    using namespace detail::navigationController;
    if (const auto tracked = largeTitleScrollView_.lock(); tracked && largeTitleObserver_) {
        tracked->removeScrollObserver(largeTitleObserver_);
    }
    largeTitleScrollView_.reset();
    largeTitleInteractive_ = false;
    if (largeTitleView_) {
        // On push, the outgoing large title slides away with its content and stays opaque.
        const auto host = largeTitleView_->superview();
        if (changing_ && host && host != navigationBar_) {
            if (outgoingLargeTitleView_) {
                outgoingLargeTitleView_->removeFromSuperview();
            }
            outgoingLargeTitleView_ = largeTitleView_;
        } else {
            largeTitleView_->removeFromSuperview();
        }
        largeTitleView_.reset();
    }
    largeTitleController_ = controller;
    if (!controller) {
        largeTitleHeight_ = 0;
        return;
    }
    // The bar adopts the controller's height immediately from its item layout heights and content
    // scroll view offset.
    largeTitleView_ = std::make_shared<LargeTitleView>();
    largeTitleView_->setTitle(largeTitleText(*controller));
    largeTitleRestingHeight_ = largeTitleView_->restingHeight(navigationBar_->traitCollection());
    largeTitleLayoutWidth_ = navigationBar_->bounds().size.width;
    const auto scrollView =
        controller->isViewLoaded() ? controller->contentOrObservableScrollView(ScreenEdge::Top) : nullptr;
    largeTitleHeight_ = calculateTopViewFramesFromLayoutHeights(scrollView.get()) - barRowHeight;
    largeTitleView_->setAlpha(largeTitleHeight_ > 0 ? 1 : 0);
}

double
NavigationController::possibleTopViewsHeightBasedOnContentOffsetForScrollView(const ScrollView &scrollView) {
    // _possibleTopViewsHeightBasedOnContentOffsetForScrollView: the bar height the content's offset leaves
    // room for below the top safe area, the latter capped at the scroll view's adjusted top inset. UiUi's
    // scroll views allow no navigation overlap (_allowedNavigationOverlapAmount).
    const double topSafe = std::min(view()->safeAreaInsets().top, scrollView.adjustedContentInset().top_);
    return -scrollView.contentOffset().y - topSafe;
}

double NavigationController::calculateTopViewFramesFromLayoutHeights(const ScrollView *scrollView) {
    const double minimum = barRowHeight;
    const double preferred = barRowHeight + largeTitleRestingHeight_;
    const auto content = scrollView ? scrollView->contentSize() : ipr::Size{};
    double proposed = preferred;
    if (content.width > 0 && content.height > 0) {
        proposed = possibleTopViewsHeightBasedOnContentOffsetForScrollView(*scrollView);
        if (proposed == 0) {
            proposed = preferred;
        }
    }
    return preferred - proposed < 0.05 ? preferred : minimum;
}

void NavigationController::reloadLargeTitleRestingHeight() {
    // Re-measures the large title row at rest with the bar's current traits and applies it as a layout at
    // rest would: an unfolded row takes the new height, a folded one stays folded; during an interactive
    // scroll the bar follows the content with the new range.
    if (!largeTitleView_) {
        return;
    }
    largeTitleLayoutWidth_ = navigationBar_->bounds().size.width;
    const double resting = largeTitleView_->restingHeight(navigationBar_->traitCollection());
    if (resting == largeTitleRestingHeight_) {
        return;
    }
    if (largeTitleHeight_ > 0 && !largeTitleInteractive_) {
        largeTitleHeight_ = resting;
    }
    largeTitleRestingHeight_ = resting;
    view()->setNeedsLayout();
}

std::string NavigationController::largeTitleText(ViewController &controller) const {
    const auto &title = controller.navigationItem()->title();
    return title.empty() ? controller.title() : title;
}

void NavigationController::updateLargeTitle() {
    using namespace detail::navigationController;
    if (updatingLargeTitle_ || !navigationBar_) {
        return;
    }
    if (!changing_ && outgoingLargeTitleView_) {
        outgoingLargeTitleView_->removeFromSuperview();
        outgoingLargeTitleView_.reset();
    }
    const auto top = topViewController();
    const bool shows = top && top->isViewLoaded() && !navigationBarHidden_ && showsLargeTitle(top);
    const auto controller = shows ? top : nullptr;
    if (largeTitleController_.lock() != controller) {
        setLargeTitleController(controller);
        // When a split view collapses and lets a controller show its large title while scrolled to the
        // top, unfold the title on first appearance instead of leaving the inline bar's folded height.
        const auto changed = std::find_if(
            largeTitleContextChangedControllers_.begin(),
            largeTitleContextChangedControllers_.end(),
            [&](const auto &entry) { return controller && entry.lock() == controller; }
        );
        if (changed != largeTitleContextChangedControllers_.end()) {
            largeTitleContextChangedControllers_.erase(changed);
            const auto scrollView = controller->contentOrObservableScrollView(ScreenEdge::Top);
            if (largeTitleHeight_ <= 0 && (!scrollView || scrollView->contentOffset().y <=
                                                              scrollView->minimumContentOffset().y + 0.5)) {
                largeTitleHeight_ = largeTitleRestingHeight_;
                largeTitleView_->setAlpha(1);
            }
        }
        // The bar changes its height with the controller.
        view()->setNeedsLayout();
    }
    std::shared_ptr<ScrollView> scrollView;
    if (top && top->isViewLoaded()) {
        top->updateContentScrollViewsForNavigation(navigationBar_->isTranslucent());
        scrollView = top->contentOrObservableScrollView(ScreenEdge::Top);
    }
    if (scrollView) {
        // The observed scroll view's layout collapses its top spacing while the bar's height follows its
        // offset. Leaving the top does not reset it.
        scrollView->setShouldAdjustLayoutToCollapseTopSpacing(controller != nullptr);
    }
    // The content scroll view is observed for its large title and, with iOS 26's bars, to emulate the
    // chromeless bars everywhere, while the bar shows. Starting or updating the observation reports the
    // scroll view once.
    const auto observed = navigationBarHidden_ ? nullptr : scrollView;
    if (auto tracked = largeTitleScrollView_.lock(); observed != tracked) {
        if (!largeTitleObserver_) {
            largeTitleObserver_ = std::make_shared<LargeTitleScrollObserver>(
                std::weak_ptr(std::static_pointer_cast<NavigationController>(shared_from_this()))
            );
        }
        if (tracked) {
            tracked->removeScrollObserver(largeTitleObserver_);
        }
        if (observed) {
            observed->addScrollObserver(largeTitleObserver_);
        }
        largeTitleScrollView_ = observed;
        largeTitleInteractive_ = false;
    }
    if (observed) {
        updateManualScrollEdgeAppearanceProgress(*observed, *top->navigationItem());
    }
    if (!controller) {
        navigationBar_->setLargeTitleHeight(0, false);
        return;
    }
    const auto title = largeTitleText(*top);
    const bool retitled = largeTitleView_->title() != title;
    largeTitleView_->setTitle(title);
    largeTitleView_->setLeadingMargin(view()->layoutMargins().left);
    // The bar caches the resting large-title height until the title text or layout width changes, or an
    // interactive scroll begins. A text size change alone re-measures the title view while keeping the
    // cached bar height until a relayout trigger occurs.
    if (retitled || navigationBar_->bounds().size.width != largeTitleLayoutWidth_) {
        reloadLargeTitleRestingHeight();
    }
    const double resting = largeTitleRestingHeight_;
    // The title sits in the content scroll view just above its content; without one it stays in the
    // bar's large title row.
    const std::shared_ptr<View> host =
        scrollView ? std::static_pointer_cast<View>(scrollView) : navigationBar_;
    if (largeTitleView_->superview() != host) {
        if (const auto previous = std::dynamic_pointer_cast<ScrollView>(largeTitleView_->superview())) {
            previous->setDonatedTitleView(nullptr);
        }
        largeTitleView_->removeFromSuperview();
        host->addSubview(largeTitleView_);
        // The scroll view the title is donated to mirrors it with itself; in the bar it is not mirrored.
        if (scrollView) {
            scrollView->setDonatedTitleView(largeTitleView_);
        } else {
            largeTitleView_->setFlipsHorizontalAxis(false);
        }
    }
    const double width = host->bounds().size.width;
    View::performWithoutAnimation([&] {
        largeTitleView_->setFrame(
            scrollView ? ipr::Rect{0, -resting, width, resting} : ipr::Rect{0, barRowHeight, width, resting}
        );
    });
    navigationBar_->setLargeTitleHeight(std::min(largeTitleHeight_, resting), largeTitleHeight_ > 0);
}

void NavigationController::traitCollectionDidChange(const TraitCollection &previous) {
    ViewController::traitCollectionDidChange(previous);
    // The large title's label takes the new text size and aligns its baseline in its row again.
    if (largeTitleView_ &&
        previous.preferredContentSizeCategory != traitCollection().preferredContentSizeCategory) {
        largeTitleView_->setNeedsLayout();
    }
    // A split view's primary column shows no automatic large title (showsLargeTitle). The bar reads the
    // context from its own traits, which it receives after this call, in the layout that follows.
    if (navigationBar_ &&
        previous.splitViewControllerContext != traitCollection().splitViewControllerContext) {
        largeTitleContextChangedControllers_.clear();
        for (const auto &controller : stack_) {
            if (controller != largeTitleController_.lock()) {
                largeTitleContextChangedControllers_.push_back(controller);
            }
        }
        view()->setNeedsLayout();
        navigationBar_->setNeedsLayout();
    }
}

void NavigationController::applyLargeTitleHeight(double height, double velocity) {
    if (height == largeTitleHeight_) {
        return;
    }
    // Switch titles when the bar crosses its folded height; during interactive scrolling the large
    // title fades over 0.2 seconds ((0.42, 0, 0.58, 1)) and the inline title springs, otherwise both
    // switch immediately.
    const bool expanded = height > 0;
    std::optional<double> titleVelocity;
    if (expanded != (largeTitleHeight_ > 0)) {
        if (largeTitleView_) {
            const auto view = largeTitleView_;
            if (largeTitleInteractive_) {
                View::animate(
                    0.2,
                    0,
                    AnimationOptions(AnimationCurve::EaseInOut, 1, false, false, false, true),
                    [view, expanded] { view->setAlpha(expanded ? 1 : 0); }
                );
            } else {
                View::performWithoutAnimation([view, expanded] { view->setAlpha(expanded ? 1 : 0); });
            }
        }
        if (largeTitleInteractive_) {
            titleVelocity = velocity;
        }
    }
    // The bar shows its large title inside a 0.2 second animation during an interactive scroll, so
    // the edge effect's switch away from the thin film animates; folding is reported outside it.
    const bool unfolds = expanded && largeTitleHeight_ <= 0;
    largeTitleHeight_ = height;
    updatingLargeTitle_ = true;
    animatesTopEdgeBar_ = unfolds && largeTitleInteractive_;
    const auto scrollView = largeTitleScrollView_.lock();
    const auto restore = [&] {
        animatesTopEdgeBar_ = false;
        updatingLargeTitle_ = false;
        if (scrollView) {
            scrollView->setProgrammaticScrollEnabled(true);
        }
    };
    if (scrollView) {
        scrollView->setProgrammaticScrollEnabled(!largeTitleInteractive_);
    }
    try {
        navigationBar_->setLargeTitleHeight(
            std::min(height, largeTitleRestingHeight_), expanded, titleVelocity
        );
        view()->setNeedsLayout();
        view()->layoutIfNeeded();
    } catch (...) {
        restore();
        throw;
    }
    restore();
    updateLargeTitle();
}

void NavigationController::largeTitleScrollViewDidScroll(ScrollView &scrollView) {
    // _calculateTopViewFramesForLayoutWithViewController:contentScrollView:navBarFrame:topPaletteFrame:
    // topLayoutType: with the offset-tracking layout: the bar's height follows how far the content moved
    // past its rest (-offset - adjusted top). While the person scrolls it follows 1:1 and stretches on
    // overscroll; otherwise a height between folded and unfolded unfolds. A scroll view without content
    // outside an interactive scroll keeps the unfolded height.
    if (updatingLargeTitle_ || largeTitleScrollView_.lock().get() != &scrollView ||
        !largeTitleController_.lock()) {
        return;
    }
    const auto contentSize = scrollView.contentSize();
    if (!largeTitleInteractive_ && (contentSize.width <= 0 || contentSize.height <= 0)) {
        applyLargeTitleHeight(largeTitleRestingHeight_, scrollView.scrollingVelocity().y);
        return;
    }
    // The content's inset counts the bar up to its unfolded height, so a stretch is measured again
    // from there.
    const double counted = std::min(largeTitleHeight_, largeTitleRestingHeight_);
    const double delta = -scrollView.contentOffset().y - scrollView.adjustedContentInset().top_;
    const double height = counted + delta;
    const double scale = traitCollection().displayScale > 0 ? traitCollection().displayScale : 1;
    const double next = largeTitleInteractive_ ? std::max(0.0, std::round(height * scale) / scale)
                                               : (height <= 0 ? 0 : largeTitleRestingHeight_);
    applyLargeTitleHeight(next, scrollView.scrollingVelocity().y);
}

void NavigationController::updateManualScrollEdgeAppearanceProgress(
    ScrollView &scrollView, NavigationItem &item
) {
    const double distance = 4;
    const double moved = scrollView.contentOffset().y + scrollView.adjustedContentInset().top_;
    const double progress = moved < 0 ? 0 : (moved < distance ? moved / distance : 1);
    View::performWithoutAnimation([&] {
        if (item.setManualScrollEdgeAppearanceProgress(progress)) {
            navigationBar_->navigationItemUpdatedScrollEdgeProgress(item, largeTitleInteractive_);
        }
    });
}

void NavigationController::setLargeTitleInteractiveScroll(ScrollView &scrollView, bool interactive) {
    // The start of an interactive scroll reloads the cached measurements it follows the content with.
    if (largeTitleScrollView_.lock().get() != &scrollView || largeTitleInteractive_ == interactive) {
        return;
    }
    largeTitleInteractive_ = interactive;
    if (interactive) {
        reloadLargeTitleRestingHeight();
    }
}

bool NavigationController::insetsOfTopViewControllerScrollViewAutomaticallyAdjustedForLargeTitleView(
    ScrollView &scrollView
) const {
    // _insetsOfTopViewControllerScrollViewAutomaticallyAdjustedForLargeTitleView: the top controller
    // extends its view under the top bar, and its content scroll view takes the top safe area into its
    // content inset: directly when it is the controller's view, else when every ancestor up to that view
    // passes the top safe area on. UiUi has no legacy navigation content inset adjustment
    // (_navigationControllerContentInsetAdjustment).
    const auto top = topViewController();
    if (!top || !top->isViewLoaded() ||
        (static_cast<unsigned>(top->edgesForExtendedLayout()) & static_cast<unsigned>(ScreenEdge::Top)) ==
            0) {
        return false;
    }
    const auto root = top->view();
    if (root.get() == &scrollView) {
        return (static_cast<unsigned>(scrollView.edgesApplyingSafeAreaInsetsToContentInset()) &
                static_cast<unsigned>(ScreenEdge::Top)) != 0;
    }
    for (auto ancestor = scrollView.superview(); ancestor && ancestor != root;
         ancestor = ancestor->superview()) {
        // Views pass every edge on; a scroll view keeps those it applies to its own content inset.
        if (const auto enclosing = std::dynamic_pointer_cast<ScrollView>(ancestor);
            enclosing && (static_cast<unsigned>(enclosing->edgesPropagatingSafeAreaInsetsToSubviews()) &
                          static_cast<unsigned>(ScreenEdge::Top)) == 0) {
            return false;
        }
    }
    return true;
}

EdgeInsets NavigationController::revealableContentPaddingForObservedScrollView(ScrollView &scrollView, bool) {
    // While folded, the range that brings the large title back, min(max - min, max(0, max - bar height))
    // of the intrinsic height range (_heightRangeOfTopViews). UiUi has no palette and no bar minimization.
    if (!largeTitleController_.lock() || largeTitleScrollView_.lock().get() != &scrollView ||
        !insetsOfTopViewControllerScrollViewAutomaticallyAdjustedForLargeTitleView(scrollView)) {
        return {};
    }
    const double range = largeTitleRestingHeight_;
    const double barHeight = barRowHeight + largeTitleHeight_;
    return {std::min(range, std::max(0.0, barRowHeight + range - barHeight)), 0, 0, 0};
}

EdgeInsets NavigationController::collapsableContentPaddingForObservedScrollView(ScrollView &scrollView) {
    // The bar's height above its minimum, which short content may scroll to fold the large title.
    if (!largeTitleController_.lock() || largeTitleScrollView_.lock().get() != &scrollView ||
        !insetsOfTopViewControllerScrollViewAutomaticallyAdjustedForLargeTitleView(scrollView)) {
        return {};
    }
    return {std::max(0.0, largeTitleHeight_), 0, 0, 0};
}

void NavigationController::largeTitleScrollViewWillEndDragging(ScrollView &scrollView, ipr::Point &target) {
    if (largeTitleScrollView_.lock().get() != &scrollView || !largeTitleController_.lock() ||
        !insetsOfTopViewControllerScrollViewAutomaticallyAdjustedForLargeTitleView(scrollView)) {
        return;
    }
    const double base = -view()->safeAreaInsets().top;
    const auto inset = scrollView.adjustedContentInset();
    const bool scrolls = scrollView.contentSize().height + inset.top_ + inset.bottom_ +
                             scrollView.revealableContentPadding().top >
                         scrollView.bounds().size.height + 0.0001;
    const double expanded = base - (barRowHeight + largeTitleRestingHeight_);
    if (!scrolls) {
        if (target.y > expanded) {
            target.y = expanded;
        }
        return;
    }
    const double folded = base - barRowHeight;
    if (target.y >= folded || target.y <= expanded) {
        return;
    }
    target.y = target.y <= (folded + expanded) * 0.5 ? expanded : folded;
}

void NavigationController::setPreferredContentSize(ipr::Size size) {
    if (size.width != 0 || size.height != 0) {
        if (!navigationBarHidden_ && navigationBar_) {
            size.height += navigationBar_->bounds().size.height;
        }
    }
    ViewController::setPreferredContentSize(size);
}

ipr::Size NavigationController::preferredContentSize() const {
    auto size = ViewController::preferredContentSize();
    if (size.width != 0 || size.height != 0) {
        return size;
    }
    const auto top = topViewController();
    if (!top) {
        return size;
    }
    const auto child = top->preferredContentSize();
    size.width = std::max(child.width, size.width);
    if (child.height != 0) {
        size.height = child.height +
                      (!navigationBarHidden_ && navigationBar_ ? navigationBar_->bounds().size.height : 0);
    }
    return size;
}
} // namespace uiui
