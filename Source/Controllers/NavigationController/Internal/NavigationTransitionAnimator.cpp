//
//  Created by ktiays on 2026/9/23.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Controllers/NavigationController/Internal/NavigationTransitionAnimator.h"
#include "Source/Controllers/NavigationController/Internal/ParallaxDimmingView.h"
#include "Source/Controllers/NavigationController/Internal/ParallaxTransitionCardView.h"
#include "Source/Controllers/NavigationController/Internal/VisualEffectBackdropView.h"
#include "UiUi/Controllers/ViewController.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace uiui {
namespace {
ipr::Rect interpolate(ipr::Rect from, ipr::Rect to, double progress) {
    return {
        (1 - progress) * from.origin.x + progress * to.origin.x,
        (1 - progress) * from.origin.y + progress * to.origin.y,
        (1 - progress) * from.size.width + progress * to.size.width,
        (1 - progress) * from.size.height + progress * to.size.height
    };
}

bool isBackgroundSolidColor(const View &view) {
    return view.backgroundColor().components(view.traitCollection()).alpha == 1;
}
} // namespace

double NavigationTransitionAnimator::transitionDuration(const TransitionContext &) const {
    return 0.35;
}

void NavigationTransitionAnimator::animateTransition(const std::shared_ptr<TransitionContext> &context) {
    animateOrCreatePropertyAnimatorForTransition(context);
}

double NavigationTransitionAnimator::gapBetweenViews() const {
    // The transition style is 0 for ordinary navigation, which has no gap.
    return 0;
}

double NavigationTransitionAnimator::parallaxOffset(const TransitionContext &context) {
    const auto container = context.containerView();
    return std::round((container ? container->bounds().size.width : 0) * 0.7);
}

void NavigationTransitionAnimator::animateOrCreatePropertyAnimatorForTransition(
    const std::shared_ptr<TransitionContext> &context
) {
    // The system navigation transition runs on the fluid progress spring.
    context->usesNavigationSpring_ = true;
    const auto container = context->containerView();
    const auto fromController = context->viewControllerForKey(TransitionKey::From);
    const auto toController = context->viewControllerForKey(TransitionKey::To);
    const auto fromView = context->viewForKey(TransitionKey::From);
    const auto toView = context->viewForKey(TransitionKey::To);
    const bool pop = context->operation() == TransitionOperation::Pop;
    const bool reverse = shouldReverseLayoutDirection_;

    // Fluid parallax transitions wrap both pages in cards; the ordinary transition style (0) rounds
    // their corners and gives them shadows.
    containerFromView_ = std::make_shared<ParallaxTransitionCardView>();
    containerToView_ = std::make_shared<ParallaxTransitionCardView>();
    for (const auto &card : {containerFromView_, containerToView_}) {
        card->setRoundsCorners(true);
        card->setHasShadow(true);
        card->setBackgroundColor(Color::clear());
    }
    // The setup block: the destination takes its final frame, and each page moves into the content view of
    // its card.
    toView->setFrame(context->finalFrameForViewController(toController));
    const auto bounds = container->bounds();
    containerFromView_->setFrame(bounds);
    containerToView_->setFrame(bounds);
    // The dimming view covers the container; it starts dark for a pop and clear for a push.
    contentDimmingView_ = ParallaxDimmingView::make(bounds, std::nullopt);
    const double startDimming = pop ? 1 : 0;
    const double endDimming = pop ? 0 : 1;
    contentDimmingView_->setBackgroundDimmingAmount(startDimming);
    containerToView_->contentView()->insertSubview(toView, 0);
    containerFromView_->contentView()->insertSubview(fromView, 0);
    // The page on top of the transition is the outgoing page of a pop and the incoming page of a push.
    const auto &under = pop ? containerToView_ : containerFromView_;
    const auto &over = pop ? containerFromView_ : containerToView_;
    container->addSubview(under);
    container->addSubview(contentDimmingView_);
    container->addSubview(over);
    // The setup block: for the ordinary transition style without underlap clipping, a top page whose
    // background is not a solid color would show the underlaid page through it. A capture-only backdrop
    // view at the container's back takes what lies behind the container, and the top card shows that
    // capture behind its page instead.
    const auto topController = pop ? fromController : toController;
    const auto topView =
        topController && topController->isViewLoaded() ? topController->view() : (pop ? fromView : toView);
    if (!isBackgroundSolidColor(*topView)) {
        if (!captureBackdropView_) {
            captureBackdropView_ = std::make_shared<VisualEffectBackdropView>();
        }
        captureBackdropView_->setRenderMode(VisualEffectBackdropView::RenderMode::CaptureOnly);
        captureBackdropView_->setFrame(bounds);
        // The capture group is scoped to this transition instance.
        char name[64];
        std::snprintf(name, sizeof(name), "NavigationParallaxTransition-%p", static_cast<const void *>(this));
        captureBackdropView_->setCaptureGroup(std::string(name));
        container->insertSubview(captureBackdropView_, 0);
        over->setBackdropCaptureGroup(captureBackdropView_->captureGroup());
    }

    const auto from = containerFromView_;
    const auto to = containerToView_;
    const auto dimming = contentDimmingView_;
    const auto weakContext = std::weak_ptr(context);
    const double gap = gapBetweenViews();
    // The completion block: the pages return to the container below their cards, and the cards and the
    // dimming view leave, before the context completes.
    const auto capture = captureBackdropView_;
    context->animatorCompletion_ = [from, to, dimming, capture, fromView, toView](bool) {
        const auto container = from->superview();
        if (container) {
            const auto children = container->subviews();
            const auto indexOf = [&](const std::shared_ptr<View> &view) {
                return static_cast<size_t>(
                    std::distance(children.begin(), std::find(children.begin(), children.end(), view))
                );
            };
            // -insertSubview:belowSubview: for the source below its card, then the destination below its.
            if (fromView->superview() == from->contentView()) {
                container->insertSubview(fromView, indexOf(from));
            }
            const auto updated = container->subviews();
            const auto toIndex = static_cast<size_t>(
                std::distance(updated.begin(), std::find(updated.begin(), updated.end(), to))
            );
            if (toView->superview() == to->contentView() && toIndex <= updated.size()) {
                container->insertSubview(toView, std::min(toIndex, updated.size()));
            }
        }
        to->removeFromSuperview();
        from->removeFromSuperview();
        dimming->removeFromSuperview();
        if (capture) {
            capture->removeFromSuperview();
        }
    };
    // The in-process progress block interpolates the card frames and the dimming amount. The endpoints
    // come from the container's current bounds, so a resize during the transition keeps the cards aligned
    // with the container.
    context->animate(
        transitionDuration(*context),
        [weakContext,
         from,
         to,
         dimming,
         fromController,
         toController,
         fromView,
         toView,
         pop,
         reverse,
         gap,
         startDimming,
         endDimming](double progress) {
            const auto current = weakContext.lock();
            const auto container = current ? current->containerView() : nullptr;
            if (!container) {
                return;
            }
            const auto bounds = container->bounds();
            const double width = bounds.size.width;
            const double parallax = parallaxOffset(*current);
            auto fromEnd = bounds;
            auto toStart = bounds;
            if (pop) {
                fromEnd.origin.x += reverse ? -(width + gap) : width + gap;
                toStart.origin.x += reverse ? width - parallax + gap : -(width - parallax + gap);
            } else {
                fromEnd.origin.x += reverse ? width - parallax + gap : -(width - parallax + gap);
                toStart.origin.x += reverse ? -(width + gap) : width + gap;
            }
            to->setFrame(interpolate(toStart, bounds, progress));
            from->setFrame(interpolate(bounds, fromEnd, progress));
            dimming->setFrame(bounds);
            dimming->setBackgroundDimmingAmount((1 - progress) * startDimming + progress * endDimming);
            toView->setFrame(current->finalFrameForViewController(toController));
            fromView->setFrame(current->finalFrameForViewController(fromController));
        }
    );
}

void NavigationTransitionAnimator::animationEnded(bool) {
    // The completion block removed the composition; the animator releases it.
    containerFromView_.reset();
    containerToView_.reset();
    contentDimmingView_.reset();
    captureBackdropView_.reset();
}
} // namespace uiui
