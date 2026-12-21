//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Menus/ContextMenu/Internal/LiquidMorph/LiquidMorphAnimationContext/LiquidMorphAnimationContext.h"
#include "Source/Menus/ContextMenu/Internal/LiquidMorph/MorphAnimationContainerView/MorphAnimationContainerView.h"
#include "Source/Menus/ContextMenu/Internal/LiquidMorph/ReparentingView/ReparentingView.h"
#include "Source/Animation/ViewAnimation/InProcessAnimationHost.h"
#include "UiUi/Application/Window.h"
#include <algorithm>

namespace uiui::detail::contextMenu {
namespace {
const MorphableCoordinator *morphable(const animationKit::MorphItemCoordinator *item) {
    return dynamic_cast<const MorphableCoordinator *>(item);
}

std::vector<std::shared_ptr<View>> ancestry(const std::shared_ptr<View> &view) {
    std::vector<std::shared_ptr<View>> chain;
    for (auto current = view; current; current = current->superview()) {
        chain.push_back(current);
    }
    std::reverse(chain.begin(), chain.end());
    return chain;
}

bool drawsInFront(const std::shared_ptr<View> &later, const std::shared_ptr<View> &earlier) {
    const auto a = ancestry(later);
    const auto b = ancestry(earlier);
    size_t common = 0;
    while (common < a.size() && common < b.size() && a[common] == b[common]) {
        ++common;
    }
    if (common == 0) {
        return false;
    }
    if (common == a.size()) {
        return false;
    }
    if (common == b.size()) {
        return true;
    }
    const auto siblings = a[common - 1]->subviews();
    const auto laterIndex = std::find(siblings.begin(), siblings.end(), a[common]) - siblings.begin();
    const auto earlierIndex = std::find(siblings.begin(), siblings.end(), b[common]) - siblings.begin();
    return laterIndex > earlierIndex;
}

std::shared_ptr<View> frontmostView(const std::vector<std::shared_ptr<View>> &views) {
    std::shared_ptr<View> result;
    for (const auto &view : views) {
        if (!view || !view->window()) {
            continue;
        }
        if (!result || drawsInFront(view, result)) {
            result = view;
        }
    }
    return result;
}

const MorphableCoordinator *
frontmostItem(const std::vector<const animationKit::MorphItemCoordinator *> &items) {
    std::vector<std::shared_ptr<View>> views;
    for (const auto *item : items) {
        if (const auto *coordinator = morphable(item)) {
            if (auto view = coordinator->view()) {
                views.push_back(std::move(view));
            }
        }
    }
    const auto frontmost = frontmostView(views);
    if (!frontmost) {
        return nullptr;
    }
    for (const auto *item : items) {
        if (const auto *coordinator = morphable(item); coordinator && coordinator->view() == frontmost) {
            return coordinator;
        }
    }
    return nullptr;
}
} // namespace

MorphableCoordinator::MorphableCoordinator(
    std::weak_ptr<View> view,
    std::weak_ptr<View> targetContainer,
    std::weak_ptr<View> overrideReparentingContainer
)
    : view_(std::move(view)), targetContainer_(std::move(targetContainer)),
      overrideReparentingContainer_(std::move(overrideReparentingContainer)) {}

LiquidMorphAnimationContext::LiquidMorphAnimationContext(std::weak_ptr<View> clientContainerView)
    : clientContainerView_(std::move(clientContainerView)),
      container_(MorphAnimationContainerView::create()) {
    container_->setUserInteractionEnabled(true);
    container_->setName("LiquidMorphAnimation.Container");
}

LiquidMorphAnimationContext::~LiquidMorphAnimationContext() {
    teardown();
}

void LiquidMorphAnimationContext::configureMorphAnimationHierarchyIfNeeded(
    const animationKit::MorphItemCoordinator *initialItem
) {
    if (container_->window()) {
        return;
    }
    std::shared_ptr<View> parent = clientContainerView_.lock();
    if (!parent) {
        const auto *item = morphable(initialItem);
        const auto view = item ? item->view() : nullptr;
        parent = view ? std::static_pointer_cast<View>(view->window()) : nullptr;
    }
    if (!parent) {
        return;
    }
    View::performWithoutAnimation([&] {
        parent->insertSubview(container_, 0);
        container_->setFrame(parent->bounds());
    });
}

void LiquidMorphAnimationContext::configureReparentingView(
    const std::vector<const animationKit::MorphItemCoordinator *> &items
) {
    const auto *item = frontmostItem(items);
    const auto itemView = item ? item->view() : nullptr;
    if (!itemView) {
        return;
    }
    auto container = item->overrideReparentingContainer();
    if (!container) {
        container = item->targetContainer();
    }
    if (!container) {
        return;
    }
    auto reparenting = reparentingView(container);
    if (!reparenting) {
        reparenting = ReparentingView::create(container_);
        View::performWithoutAnimation([&] {
            reparenting->setFrame({0, 0, 100, 100});
            reparenting->setAlpha(0);
        });
    }
    // The reference view: the frontmost of the item's view and the previous reference when that is
    // still in the container.
    auto reference = itemView;
    if (const auto previous = previousReparentingReferenceView_.lock();
        previous && previous->superview() == container) {
        reference = frontmostView({itemView, previous});
        if (!reference) {
            reference = itemView;
        }
    }
    previousReparentingReferenceView_ = reference;
    // -insertSubview:aboveSubview: the reference when it is the container's subview, else -addSubview:.
    auto subviews = container->subviews();
    const auto referenceAt = std::find(subviews.begin(), subviews.end(), reference);
    if (referenceAt != subviews.end()) {
        const bool placed = referenceAt + 1 != subviews.end() && *(referenceAt + 1) == reparenting;
        if (!placed) {
            if (reparenting->superview()) {
                reparenting->removeFromSuperview();
            }
            subviews = container->subviews();
            const auto index = std::find(subviews.begin(), subviews.end(), reference) - subviews.begin() + 1;
            container->insertSubview(reparenting, static_cast<size_t>(index));
        }
    } else if (reparenting->superview() != container || container->subviews().back() != reparenting) {
        if (reparenting->superview()) {
            reparenting->removeFromSuperview();
        }
        container->addSubview(reparenting);
    }
    if (!reparentingView(container)) {
        reparentingViews_.emplace_back(container, reparenting);
    }
    if (reparentingViews_.size() == 1) {
        View::performWithoutAnimation([&] { reparenting->setAlpha(1); });
        return;
    }
    const auto views = reparentingViews();
    animateUsingSpringBehavior({1.0, 0.2}, false, [&] {
        for (const auto &view : views) {
            view->setAlpha(view == reparenting ? 1 : 0);
        }
    });
}

void LiquidMorphAnimationContext::teardown() {
    container_->removeFromSuperview();
    for (const auto &[container, view] : reparentingViews_) {
        view->removeFromSuperview();
    }
    reparentingViews_.clear();
    previousReparentingReferenceView_.reset();
}

void LiquidMorphAnimationContext::removeFromHierarchyAtRest() {
    container_->removeFromSuperview();
    for (const auto &[container, view] : reparentingViews_) {
        view->removeFromSuperview();
    }
}

void LiquidMorphAnimationContext::setReparentingViewsUserInteractionEnabled(bool enabled) {
    for (const auto &[container, view] : reparentingViews_) {
        view->setUserInteractionEnabled(enabled);
    }
}

std::vector<std::shared_ptr<ReparentingView>> LiquidMorphAnimationContext::reparentingViews() const {
    std::vector<std::shared_ptr<ReparentingView>> views;
    for (const auto &[container, view] : reparentingViews_) {
        views.push_back(view);
    }
    return views;
}

std::shared_ptr<ReparentingView>
LiquidMorphAnimationContext::reparentingView(const std::shared_ptr<View> &container) const {
    for (const auto &[key, view] : reparentingViews_) {
        if (key.lock() == container) {
            return view;
        }
    }
    return nullptr;
}

} // namespace uiui::detail::contextMenu
